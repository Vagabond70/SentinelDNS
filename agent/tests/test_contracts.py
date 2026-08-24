import sys; from pathlib import Path
sys.path.insert(0, str(Path(__file__).parents[1]))
from tools.registry import TOOLS
from src.contracts import Permission
assert len(TOOLS) == 10
assert next(t for t in TOOLS if t.name == "flush_cache").permission is Permission.PRIVILEGED
