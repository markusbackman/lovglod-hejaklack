#!/usr/bin/env python3
"""Build build/astrofan.acpk with Agent Buddy's pack builder.

Install it from Agent Buddy's settings page (Characters, Add character pack) or
with `npm run character <path to astrofan.acpk>` in the Agent Buddy checkout.
"""
import agent_buddy
from character_pack import build_character, decode, read_assets_partition
from validate_frames import CHARACTER


def main():
    pack = build_character(agent_buddy.ROOT, CHARACTER)
    info = decode(pack, read_assets_partition(agent_buddy.ROOT)["size"])
    output = CHARACTER / "build" / f"{info['id']}.acpk"
    output.parent.mkdir(exist_ok=True)
    output.write_bytes(pack)
    print(f"{output}: {info['total_bytes']:,} bytes, SHA256 {info['sha256']}")


if __name__ == "__main__":
    main()
