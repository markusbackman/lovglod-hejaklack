"""Where the Agent Buddy repository is, for its pack format tools.

Set AGENT_BUDDY to its checkout; the default is an agent-buddy folder next to
this project.
"""
import os
import sys
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[3]
ROOT = Path(os.environ.get("AGENT_BUDDY", PROJECT.parent / "agent-buddy")).resolve()
if not (ROOT / "tools/character_pack.py").is_file():
    raise SystemExit(f"Agent Buddy not found at {ROOT}. Set AGENT_BUDDY to its checkout.")
sys.path[:0] = [str(ROOT / "tools"), str(Path(__file__).resolve().parent)]
