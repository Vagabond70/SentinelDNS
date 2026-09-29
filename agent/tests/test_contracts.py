import sys; from pathlib import Path
sys.path.insert(0, str(Path(__file__).parents[1]))
from tools.registry import TOOLS
from src.contracts import Permission
assert len(TOOLS) == 7
assert next(t for t in TOOLS if t.name == "test_upstream").permission is Permission.READ_ONLY
assert not any(tool.permission is Permission.SAFE_WRITE for tool in TOOLS)
privileged = [tool for tool in TOOLS if tool.permission is Permission.PRIVILEGED]
assert privileged and all(tool.requires_approval for tool in privileged)