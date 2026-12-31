# AGENTS.md — read HANDOFF.md first

The work on this machine is the **Xiaomi 17 (pudding) iOS 27.3 port**.

**Before doing anything, read `/Users/ilya/HANDOFF.md`** (same file in the repo: `/Users/ilya/pudding-port/HANDOFF.md`). It says where everything lives (repo, build VM, phone flashing/log commands, ChatGPT/arena helpers, logs, memories), the goal order (**SIM → GPU → camera**), what is done, and what is in flight (the eSIM-as-primary switch).

Then read the project memory topics named in HANDOFF.md §1 (under `/Users/ilya/.qwen/projects/-Users-ilya-77513f91e0d1c1f4/memory/`) — they hold the user's standing rules, especially:

- keep GitHub updated always (commit + push after every step; repo https://github.com/Ilya0khiriv/ios27-pudding-port);
- never time-box or limit an AI's answer (arena.ai / ChatGPT);
- always give a new AI the GitHub link + commit of the changed source;
- when the ChatGPT limit is hit, use arena.ai;
- verify every change by running it on the phone and reading the log;
- no markdown tables in chat replies.
