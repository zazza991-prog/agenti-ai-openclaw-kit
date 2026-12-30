#!/usr/bin/env python3
"""Update only OpenClaw browser configuration; preserve Gemini and Telegram."""
import json
from pathlib import Path
p = Path.home() / 'agente/data/openclaw/openclaw.json'
config = json.loads(p.read_text())
config['browser'] = {
    'enabled': True,
    'defaultProfile': 'agente',
    'ssrfPolicy': {'allowedHostnames': ['browser']},
    'profiles': {'agente': {'cdpUrl': 'http://browser:9222', 'attachOnly': True}}
}
p.write_text(json.dumps(config, indent=2, ensure_ascii=False) + '\n')
p.chmod(0o600)
print('Browser configuration updated; model and Telegram preserved.')
