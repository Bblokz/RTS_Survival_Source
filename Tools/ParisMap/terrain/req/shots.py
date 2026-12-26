"""The fixed pictures of the open map; with PARIS_LOOK=1 the pictures in play mode with units follow in the same session."""
import os
_job = [paris_shots.start(os.environ.get("PARIS_TAG", "r1"), [v for v in os.environ.get("PARIS_VIEWS", "").split(",") if v] or None)]


def _chain():
    if not _job[0]():
        return False
    if len(_job) == 1 and os.environ.get("PARIS_LOOK"):
        import paris_play; importlib.reload(paris_play)
        _job.append(None)
        _job[0] = paris_play.start("look", os.environ.get("PARIS_TAG", "r1"))
        return False
    return True


_defer = _chain
