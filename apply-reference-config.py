#!/usr/bin/env python3
"""Apply the project settings of the book kit to an openclaw.json created by the official onboarding.

Only the sections listed below are written; model/provider choices, gateway authentication
and everything else created by the onboarding are preserved. A timestamped backup is saved first.
Run it while the Gateway is stopped, or let the Gateway hot-reload the change.
"""
import argparse
import json
import shutil
import time
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--config", default=str(Path.home() / "agente/data/openclaw/openclaw.json"),
                    help="path of openclaw.json on the host")
parser.add_argument("--agent-name", default="Krab", help="display name of the agent")
parser.add_argument("--emoji", default=None, help="optional emoji for the agent identity")
parser.add_argument("--timezone", default="Europe/Rome", help="IANA timezone of the owner")
parser.add_argument("--owner-id", default=None, help="numeric Telegram user ID of the owner")
args = parser.parse_args()

if args.owner_id and not args.owner_id.isdigit():
    raise SystemExit("--owner-id must be the numeric Telegram user ID")

path = Path(args.config)
config = json.loads(path.read_text(encoding="utf-8"))
backup = path.with_name(f"{path.name}.before-reference.{time.strftime('%Y%m%d%H%M%S')}")
shutil.copy2(path, backup)

gateway = config.setdefault("gateway", {})
gateway["mode"] = "local"
gateway["bind"] = "lan"
gateway["port"] = 18789
gateway.setdefault("auth", {}).setdefault("mode", "token")
gateway.setdefault("controlUi", {})["allowedOrigins"] = [
    "http://localhost:18789",
    "http://127.0.0.1:18789",
]

defaults = config.setdefault("agents", {}).setdefault("defaults", {})
defaults["workspace"] = "/home/node/.openclaw/workspace"
defaults["userTimezone"] = args.timezone

identity = config["agents"].setdefault("entries", {}).setdefault("main", {}).setdefault("identity", {})
identity["name"] = args.agent_name
identity.setdefault("avatar", "avatars/avatar.jpg")
if args.emoji:
    identity["emoji"] = args.emoji

telegram = config.setdefault("channels", {}).setdefault("telegram", {})
telegram.update({"enabled": True, "dmPolicy": "pairing", "groupPolicy": "disabled"})

config.setdefault("tools", {}).setdefault("exec", {})["mode"] = "auto"

if args.owner_id:
    config.setdefault("commands", {})["ownerAllowFrom"] = [f"account:telegram:default:{args.owner_id}"]

config["browser"] = {
    "enabled": True,
    "defaultProfile": "agente",
    "profiles": {"agente": {"cdpUrl": "http://browser:9222", "attachOnly": True}},
    "ssrfPolicy": {"allowedHostnames": ["browser"]},
}

path.write_text(json.dumps(config, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
path.chmod(0o600)
print(f"Project settings applied to {path} (backup: {backup.name}).")
if not args.owner_id:
    print("Owner not set yet: rerun with --owner-id after the Telegram pairing.")
