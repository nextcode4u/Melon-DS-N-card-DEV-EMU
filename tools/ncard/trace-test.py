"""Keep selector requests separate from hardware measurements."""
import runpy
from pathlib import Path

review = runpy.run_path(str(Path(__file__).with_name("trace-review.py")))["review"]
lines = ["NCard: #1 c1 08300000 len=4", "NCard: #2 c1 09000000 len=4",
         "NCard: #3 c1 08340000 len=4", "NCard: #4 c1 07000000 len=4",
         "NCard: #5 c1 09000000 len=4", "NCard: #6 c1 08380000 len=4",
         "NCard: #7 c1 09000000 len=4", "NCard: NAND save UORP commit 06a00000",
         "NCard: unhandled b7 sub=20 len=512 reason=map-read chip=2514d3ec addr=20001000",
         "NCard: commands=12 unknown=4"]
data = review(lines)
assert data["requested_slots"] == {"300000": 1, "380000": 1}
assert data["changed_requests"] == 1 and data["nand_commits"] == {"UORP": 1}
assert data["logged_exceptions"] == {"b7 map-read 2514d3ec 20001000": 1}
assert data["peak_unknown"] == 4 and data["peak_early"] is None
assert review(lines + ["NCard: attached ID 2514d3ec"] + lines)["changed_requests"] == 2
assert review(lines[:2])["peak_unknown"] is None
try:
    review(["empty"])
except ValueError:
    pass
else:
    raise AssertionError("empty trace accepted")
print("PASS requested map sequence, cancellation, reconnect, commit and missing telemetry")
