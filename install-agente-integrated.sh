#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
gcc -std=c11 -O2 -Wall -Wextra -Werror -o agente-apps agente-apps-dynamic.c
gcc -std=c11 -O2 -Wall -Wextra -Werror -o agente-apt-install agente-apt-install.c
sudo install -d -o root -g root -m 755 /etc/agente
if [ ! -e /etc/agente/approved-apps.conf ]; then
  sudo install -o root -g root -m 644 approved-apps.conf /etc/agente/approved-apps.conf
else
  echo 'Preserving existing approved-apps.conf'
fi
if [ -f /usr/local/bin/agente-apps ]; then
  sudo cp -a /usr/local/bin/agente-apps /usr/local/bin/agente-apps.before-integrated
fi
sudo install -o root -g root -m 755 agente-apps /usr/local/bin/agente-apps
sudo install -o root -g root -m 755 agente-apt-install /usr/local/sbin/agente-apt-install
printf '%s\n' 'UTENTE_LINUX ALL=(root) NOPASSWD: /usr/local/sbin/agente-apt-install *' > agente-install.sudoers
sudo visudo -cf agente-install.sudoers
sudo install -o root -g root -m 440 agente-install.sudoers /etc/sudoers.d/agente-install
sudo visudo -cf /etc/sudoers.d/agente-install
echo 'Installed. Do NOT add sudo or agente-apt-install to the OpenClaw allowlist.'
