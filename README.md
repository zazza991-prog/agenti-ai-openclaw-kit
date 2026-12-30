# Agenti AI self-hosted con OpenClaw — Kit di installazione

Questo kit accompagna il libro **"Agenti AI self-hosted con OpenClaw — Dal desktop Xubuntu a Telegram, passo per passo"**. Contiene i file di configurazione e gli script per installare **Krab**, un agente AI self-hosted basato su OpenClaw in Docker, su Xubuntu. Il libro spiega ogni file e ogni comando.

Repository e download: https://github.com/zazza991-prog/agenti-ai-openclaw-kit (pagina *Releases*).

## Ambiente di riferimento

- Xubuntu 26.10 (x86_64), Docker Engine con Compose v2
- OpenClaw `ghcr.io/openclaw/openclaw:2026.12.18`; Node Host della stessa versione sul computer
- Telegram come canale; Tailscale per l'accesso privato al browser
- Provider dei modelli a scelta (es. Google Gemini, Vercel AI Gateway)

## Contenuto

| Percorso | Funzione |
|---|---|
| `docker-compose.yml`, `docker-compose.override.yml` | Servizi Gateway, CLI e browser |
| `.env.example` | Modello delle variabili e dei segreti |
| `browser/` | Immagine Chromium con Xvfb, noVNC e proxy CDP |
| `scripts/apply-reference-config.py` | Applica le impostazioni del progetto dopo l'onboarding ufficiale |
| `scripts/configure-browser.py` | Reimposta solo la sezione browser di `openclaw.json` |
| `openclaw/openclaw.json.example` | Esempio di configurazione completa |
| `openclaw/node-exec-approvals.json` | Politica di approvazione del Node Host |
| `host/` | Sorgenti C (helper desktop, launcher, componente di installazione), catalogo applicazioni, regola sudoers, installer |
| `workspace/` | `AGENTS.md`, `SOUL.md`, `IDENTITY.md`, `USER.md`, `MEMORY.md` (vuoto), `TASKS.md` (con un esempio) |
| `cron/` | Definizione e testo del controllo proattivo orario |

## Nomi e segnaposto

L'agente si chiama **Krab**: puoi cambiarlo prima dell'installazione con il comando del §6.4 del libro. I componenti tecnici usano sempre il nome fisso `agente` (directory `/home/UTENTE_LINUX/agente`, programmi `agente-host`, `agente-apps`, `agente-apt-install`, cartella `/etc/agente`, progetto Compose, immagine `agente-browser:local`, nodo `agente-xubuntu`), che non va modificato.

| Segnaposto | Valore |
|---|---|
| `UTENTE_LINUX` | Il tuo utente Xubuntu, con **UID/GID 1000** |
| `NOME_PROPRIETARIO` | Il tuo nome, usato dall'agente |
| `DESCRIZIONE_PERSONAGGIO` | Descrizione libera in `IDENTITY.md` |

Il comando di sostituzione è nel §6.4 del libro. L'ID Telegram si imposta con `scripts/apply-reference-config.py --owner-id` (§10.3).

## Ordine di utilizzo

1. Verifica l'integrità **prima** di modificare i file: `sha256sum -c SHA256SUMS` (tutte le righe `OK`).
2. Prepara Xubuntu e Docker (Capitoli 4–5).
3. Copia il kit in `/home/UTENTE_LINUX/agente`, sostituisci i segnaposto (e, se vuoi, il nome Krab) e crea `data/openclaw`, `data/workspace`, `data/browser` (§6.3–6.5).
4. `cp .env.example .env && chmod 600 .env`; compila token del Gateway, token Telegram e chiave del provider scelto (§7.2).
5. Onboarding ufficiale, collegamento di Telegram, `apply-reference-config.py`, copia del workspace e avvio del Gateway (§8.1–8.6).
6. Associa il tuo account Telegram e registrati come proprietario (§10.3).
7. `sudo docker compose build browser && sudo docker compose up -d browser`; collaudo del browser e di Tailscale (Capitoli 11–13).
8. Compila l'helper (§16.3) ed esegui `host/install-agente-integrated.sh` (§19.4).
9. Installa la CLI OpenClaw sul computer, applica `openclaw/node-exec-approvals.json`, collega e installa il Node Host (§14.3–14.7).
10. Crea il controllo proattivo (§22.3) ed esegui il collaudo (Capitolo 27).

## Sicurezza

- `.env` e la cartella `data/` contengono segreti: non condividerli.
- noVNC non ha password: accedi solo tramite Tailscale, mai da Internet (password opzionale: libro §29, P3).
- La regola sudoers permette di eseguire come root solo il componente di installazione: approva ogni installazione con **Allow once**.
- Non aggiungere `sudo` o il componente di installazione all'elenco autorizzato di OpenClaw.
