"""When a fake device takes the steps of its plan (fake_modbus.py, fake_slmp.py, fake_fins.py, fake_s7.py, fake_enip.py).

A step "t:cmd" is taken t seconds after the runtime's clock of --click started: the fake reads the runtime's log
(--start-log, given by compare.py) and starts its clock at the line "running (" - the runtime logs it right before it
starts the clock of its clicks. A click at 2.8 s and a step at 2.8 s are then the same moment on both sides. Without
--start-log (or when the line does not come within 10 s) the clock starts at the first connection, as before.

And a step is taken only between two rounds of reads: when no request is being answered and none came for GAP
seconds - at most MAX_WAIT seconds later than t; after that (slow answers, no pause between requests) right after the
request being answered, before the next. A round of reads that a step cut in two landed on either side of it from run
to run - a read of the round before the step in one run, after it in the next, or one in flight logged after a "down" -
and the record of the requests differed although the runtime did the same. Requests that come while a step is being
taken wait for it.

Each fake calls got() when a request has come on its connection (one thread a connection), done() when it is back
waiting for the next one (and when the connection ends), sleep(s) for an answer that comes s seconds later, and
connected() for a connection it accepted.
"""
import threading
import time

GAP = 0.04
MAX_WAIT = 0.6
START_LINE = 'running ('


class PlanClock:
    def __init__(self, start_log=None):
        self.start_log = start_log
        self.first_conn = threading.Event()
        self.cv = threading.Condition()
        self.busy = set()
        self.last = time.monotonic()
        self.stepping = False

    def connected(self):
        with self.cv:
            self.last = time.monotonic()
        self.first_conn.set()

    def got(self):
        """A request has come (on the connection of this thread)."""
        with self.cv:
            while self.stepping:
                self.cv.wait()
            self.busy.add(threading.get_ident())
            self.last = time.monotonic()

    def done(self):
        """This thread's connection is back waiting for the next request, or ended."""
        with self.cv:
            if threading.get_ident() in self.busy:
                self.busy.discard(threading.get_ident())
                self.last = time.monotonic()
                self.cv.notify_all()

    def sleep(self, s):
        """A slow answer: the request waits s seconds, and a step may be taken meanwhile (with answers of 1.5 s that
        follow each other a step would otherwise wait for one; the answer is logged after the step, in every run)."""
        self.done()
        time.sleep(s)
        self.got()

    def start(self):
        """Waits for the start of the clock; its time.monotonic()."""
        if self.start_log:
            end = time.monotonic() + 10
            seen = ''
            while time.monotonic() < end:
                try:
                    with open(self.start_log, encoding='utf-8', errors='replace') as f:
                        seen = f.read()
                except OSError:
                    seen = ''
                if START_LINE in seen:
                    return time.monotonic()
                time.sleep(0.002)
        self.first_conn.wait()
        return time.monotonic()

    def run(self, plan, take):
        """Takes each step (t, command) of the plan with take(command), at its time and between two rounds."""
        t0 = self.start()
        for t, c in plan:
            at = t0 + t
            d = at - time.monotonic()
            if d > 0:
                time.sleep(d)
            with self.cv:
                while self.busy or time.monotonic() - self.last < GAP:
                    if time.monotonic() - at >= MAX_WAIT:
                        # (requests without a pause - slow answers: a request that comes now waits for the step, which
                        # is taken when the one being answered is)
                        self.stepping = True
                        while self.busy:
                            self.cv.wait()
                        break
                    self.cv.wait(0.005)
                self.stepping = True
            try:
                take(c)
            finally:
                with self.cv:
                    self.stepping = False
                    self.cv.notify_all()
