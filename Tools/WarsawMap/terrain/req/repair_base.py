# The navigation of the unchanged map as loaded from disk: the repair is compared with it, not with the build of 08:00.
pc.rebuild_navigation()
_tag0 = "r6_real_before" if REAL else "r6_copy_before"
BASE_LANE = lane()
BASE_BAD = warsaw_nav_check.run(_tag0)
BASE_TABLE = open(pc.WORK + _tag0 + "/nav.txt").read()
print("BEFORE THE REPAIR not as wanted:", BASE_BAD)
