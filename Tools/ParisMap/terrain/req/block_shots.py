# After block_try.py: the site from four sides and the standard views 01 and 09 -> <tag>/
import os
_x, _y, _ = [float(v) for v in os.environ.get("PARIS_SITE", "-10800,18800,5500").split(",")]
paris_shots.VIEWS = [("block_yaw%d" % w, _x, _y, 4200, 58, w) for w in (-90, 0, 90, 180)] + [("block_low_yaw%d" % w, _x, _y, 2600, 48, w) for w in (-90, 90)] + [v for v in paris_shots.VIEWS if v[0][:2] in ("01", "09")]
paris_shots.SPECIAL = [("block_top", _x, _y, 14000, -75, -90)]
_defer = paris_shots.start(os.environ.get("PARIS_TAG", "r5t"))
