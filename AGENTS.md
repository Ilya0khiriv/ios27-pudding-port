# AGENTS.md — read HANDOFF.md first

The work on this machine is the **Xiaomi 17 (pudding) iOS 27.3 port**.

**Harness: Qwen Code** (the user retired Goose on 2027-01-03). The standing system prompt is `/Users/ilya/QWEN.md` (mirror in the repo: `QWEN-SYSTEM-PROMPT.md`).

**Before doing anything, read `/Users/ilya/HANDOFF.md`** (same file in the repo: `/Users/ilya/pudding-port/HANDOFF.md`). Read the top §0.1 "Current state" first. It says where everything lives (repo, build VM, phone flashing/log commands, ChatGPT/arena helpers, logs, memories), the goal order (**SIM → GPU → camera**), what is done, and what is in flight.

Then read the project memory topics named in HANDOFF.md §1 (under `/Users/ilya/.qwen/projects/-Users-ilya-77513f91e0d1c1f4/memory/`) — they hold the user's standing rules, especially:

- keep GitHub updated always (commit + push after every step; repo https://github.com/Ilya0khiriv/ios27-pudding-port);
- push all changes to GitHub so ChatGPT can read the files there and write its answer there as well;
- use ChatGPT (user's Chrome tab, CDP 9222, `/private/tmp/gpt.mjs`) with the **best available model** (currently "6.3 Astra Extra High") until quota defaults to a standard model — then still use it; never time-box or limit an AI's answer;
- always give a new AI the GitHub link + commit of the changed source;
- the work runs on a **1-minute loop** — keep going, do not stop halfway;
- verify every change by running it on the phone and reading the log;
- the phone is not connected now but will be soon — check on every wake;
- no markdown tables in chat replies.
