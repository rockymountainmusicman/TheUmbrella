"""Trains a capture's recording into a NAM A2 on this computer, without the internet. TheUmbrella starts it and reads what it prints.

    umbrella_trainer speed  <input.wav>
    umbrella_trainer train  <input.wav> <recording.wav> <result.nam> [<right recording.wav> <right result.nam>] --rounds 100 --name "My amp"
                            [--gear amp] [--tone crunch] [--by me]

It prints one JSON object on a line: {"at": "speed", "round": 107.2}, {"at": "round", "done": 3, "of": 100, "left": 5400, "error": 0.02},
{"at": "done", "light": 0.03, "full": 0.004} or {"at": "failed", "why": "..."}. Anything else on its output is NAM talking.
"""
import argparse, json, shutil, sys, tempfile, time, types
from pathlib import Path

try:
    import tkinter                       # NAM's own windows, which are never opened here
except ImportError:
    class _Window(types.ModuleType):
        def __getattr__(self, name):
            if name.startswith("__"):
                raise AttributeError(name)
            return object
    for m in ("tkinter", "tkinter.filedialog", "tkinter.messagebox"):
        sys.modules[m] = _Window(m)

import matplotlib
matplotlib.use("agg")
import numpy as np
import pytorch_lightning as pl
import soundfile as sf
import torch
from nam.models.metadata import GearType, ToneType, UserMetadata
from nam.train import core

for stream in (sys.stdout, sys.stderr):  # NAM prints more than a Windows pipe can spell
    stream.reconfigure(encoding="utf-8", errors="replace")

RATE = 48000
WARM, TIMED = 3, 12                      # steps that are left out of the speed test, and the ones it is worked out from


def say(at, **what):
    print(json.dumps({"at": at, **what}), flush=True)


class Fast(Exception):
    pass


class Watch(pl.Callback):
    """Tells how far it is, and keeps the problem that NAM's trainer would otherwise swallow."""
    def __init__(self, speed, part=0, parts=1):
        self.speed, self.part, self.parts, self.steps, self.problem, self.seconds = speed, part, parts, [], None, None

    def on_train_batch_end(self, trainer, *_):
        if not self.speed:
            return
        self.steps.append(time.perf_counter())
        if len(self.steps) == WARM + TIMED + 1:
            step = float(np.median(np.diff(self.steps[WARM:])))
            self.seconds = step * trainer.num_training_batches * 1.05        # the rest: looking at the result after each round
            raise Fast

    def on_train_start(self, trainer, *_):
        self.begin = time.perf_counter()
        say("training", graphics=torch.cuda.get_device_name(0) if torch.cuda.is_available() else "", threads=torch.get_num_threads())

    def on_validation_end(self, trainer, *_):
        if self.speed or trainer.sanity_checking:
            return
        done, all_ = trainer.current_epoch + 1, trainer.max_epochs * self.parts
        left = (time.perf_counter() - self.begin) / done * (all_ - done - self.part * trainer.max_epochs)
        found = {k: float(v) for k, v in trainer.callback_metrics.items() if "ESR" in k.upper()}
        say("round", done=done + self.part * trainer.max_epochs, of=all_, left=round(left), error=min(found.values()) if found else None)

    def on_exception(self, trainer, module, problem):
        self.problem = problem


def run(signal, recording, folder, rounds, about, latency=None, speed=False, part=0, parts=1):
    watch, make = Watch(speed, part, parts), pl.Trainer.__init__

    def init(self, *a, **k):
        k["callbacks"] = list(k.get("callbacks") or []) + [watch]
        k["enable_progress_bar"] = False
        make(self, *a, **k)
    pl.Trainer.__init__ = init
    try:
        # the recording was checked when it was captured
        result = core.train(str(signal), str(recording), str(folder), epochs=rounds, latency=latency, silent=True, ignore_checks=True, user_metadata=about)
    finally:
        pl.Trainer.__init__ = make
    if watch.problem is not None and not isinstance(watch.problem, Fast):
        raise watch.problem
    return result, watch


def scores(net, latency, signal, recording):
    """The last 9 seconds are played to the model but never used to teach it. Level is matched first: the file has its own."""
    x, y = sf.read(signal, dtype="float32")[0], sf.read(recording, dtype="float32")[0]
    y = np.concatenate([np.zeros(max(0, -latency), "float32"), y[max(0, latency):], np.zeros(max(0, latency), "float32")])
    start = len(x) - 9 * RATE
    with torch.no_grad():
        heard = net(torch.tensor(x[start - net.receptive_field + 1:])[None], pad_start=False)[0].numpy()
    real = y[start:len(x) - max(0, latency)]
    out = []
    for guess in heard[:2]:
        guess = guess[:len(real)]
        guess = guess * np.dot(guess, real) / max(np.dot(guess, guess), 1e-20)
        out.append(float(np.mean((guess - real) ** 2) / np.mean(real ** 2)))
    return out


def main():
    p = argparse.ArgumentParser()
    p.add_argument("what", choices=["speed", "train"])
    p.add_argument("files", nargs="+")
    p.add_argument("--rounds", type=int, default=100)
    p.add_argument("--name", default="My capture")
    p.add_argument("--by", default="")
    p.add_argument("--gear", default="amp", choices=[g.value for g in GearType])
    p.add_argument("--tone", default="crunch", choices=[t.value for t in ToneType])
    a = p.parse_args()
    about = UserMetadata(name=a.name, modeled_by=a.by or None, gear_type=GearType(a.gear), tone_type=ToneType(a.tone))
    with tempfile.TemporaryDirectory(prefix="TheUmbrella ") as t:
        folder, signal = Path(t), a.files[0]
        if a.what == "speed":            # the signal itself, through a little distortion, stands in for a recording
            stand_in = folder / "stand-in.wav"
            sf.write(stand_in, 0.4 * np.tanh(4 * sf.read(signal)[0]), RATE, subtype="PCM_24")
            _, watch = run(signal, stand_in, folder, 1, about, speed=True)
            say("speed", round=round(watch.seconds, 1), graphics=torch.cuda.is_available())
            return
        pairs = list(zip(a.files[1::2], map(Path, a.files[2::2])))

        def onset(path):
            return core._analyze_latency(None, core._detect_input_version(str(signal))[0], str(signal), str(path), silent=True).calibration.recommended
        # a left and a right have to stay in step, so they share one delay
        delay = None if len(pairs) == 1 else min(onset(r) for r, _ in pairs)
        found, ready = [], []
        for i, (recording, target) in enumerate(pairs):
            about.name = a.name if len(pairs) == 1 else target.stem
            result, _ = run(signal, recording, folder, a.rounds, about, latency=delay, part=i, parts=len(pairs))
            if result is None or result.model is None:
                raise RuntimeError("NAM couldn't train this recording.")
            net, latency = result.model.net.cpu().eval(), result.metadata.data.latency
            found.append(scores(net, latency.calibration.recommended if latency.manual is None else latency.manual, signal, recording))
            if not found[-1][1] < 0.5:
                raise RuntimeError("The training didn't get anywhere.")
            net.sample_rate = RATE
            net.export(folder, basename=f"result {i}", user_metadata=about, other_metadata={"training": result.metadata.model_dump()})
            part = target.with_suffix(".part")   # never half a file under the real name, and never one side without the other
            shutil.copyfile(folder / f"result {i}.nam", part)
            ready.append((part, target))
        for part, target in ready:
            part.replace(target)
        say("done", light=round(max(f[0] for f in found), 5), full=round(max(f[1] for f in found), 5))


if __name__ == "__main__":
    import multiprocessing
    multiprocessing.freeze_support()
    try:
        main()
    except Exception as e:
        say("failed", why=str(e) or type(e).__name__)
        sys.exit(1)
