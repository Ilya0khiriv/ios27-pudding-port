# Question 2027-01-03 — activating the SIM combinations: eSIM/SIM, SIM/SIM

The phone is disconnected right now (analysis/design only, no device actions).
Repo: https://github.com/Ilya0khiriv/ios27-pudding-port (commit with this file + current sources).

Current sources to read:
- `dual24/mpss-current-2027-01-03.c` — current kernel modem driver (12427 lines, md5 f3de3352166d43c7ceeff32181f2c7d1)
- `dual24/cellular-current-2027-01-03.m` — current iOS cellular shim (md5 49c352daea14d52de83d980a567162c0)
- `DEVICE.md`, `HANDOFF.md` §0.1, `dual20/`, `dual21/`, `dual22/`, `dual23/`, `patches-arena-2026-12-31/chatgpt-esim-primary-switch-answer.txt`

State summary (2027-01-01):
- Hardware seen by UIM Get Slot Status 0x0047: physical slot 1 = physical SIM (2 apps, USIM READY, MegaFon), physical slot 2 = eUICC (3 apps, YOTA profile, isEUICC reported 0); EID TLV 0x12 = `02 00 00` (no readable EID).
- Layout A (pair 12, no mapping switch): logical slot 1 = physical primary GW 0x0000, logical slot 2 = eUICC secondary GW 0x0100 via UIM Change Provisioning Session 0x0038 session type 2 + AID; NAS nas2 client bound with 0x0045 TLV 0x01=1; both lines registered (dual16/17, duaLUI6).
- Swap pair 21 (UIM Switch Slot Extended 0x0062 [2,1] + readback 0x0063; persists across reboot): L1=P2 eUICC primary GW 0x0000, L2=P1 physical secondary GW 0x0100; works (dual21); LTE data on YOTA works (dual23) until the modem dies at 97 s with ipa_ipfltr.c:2837 `pkt_hdr != NULL` (separate issue).
- Current mpss.c has: map_run (modem_map modes 1..4), uim_slot_status parsing (primary_gw v[0..1], secondary_gw v[4..5], ready_aid slot1/slot2), 0x0038 primary provisioning when primary_gw==0xffff and ready_aid slot1, 0x0038 secondary provisioning (type 2) when primary_gw!=0xffff and ready_aid2, nas2 0x001E/0x0045/0x0024/0x005C/0x007C/0x0034, older UIM Switch Slot 0x0046 path.

The user asks (Russian): «разберись с тем как дальше симки активировать esim/sim sim/sim комбинации» — figure out how to activate the SIMs further, the eSIM/SIM and SIM/SIM combinations.

Questions:
1. Enumerate the SIM combinations this device (Xiaomi 17 pudding, global unit with eSIM, SM8850 modem) supports, and what the modem reports for each: physical slot 1 + eUICC slot 2 (SIM/eSIM and eSIM/SIM via mapping), two physical SIMs (SIM/SIM — is slot 2 a physical SIM slot shared with the eUICC, or eUICC-only?), eUICC-only, and whether multiple eUICC profiles can be active.
2. For each combination, give the exact activation flow and what the current mpss.c does / is missing / gets wrong: UIM 0x0047 slot status parse, 0x002F Get Cards (apps/AIDs), 0x0038 Change Provisioning Session session types 0/1/2 for primary and secondary GW with AID, 0x0062/0x0063 mapping, NAS 0x0045 bind subscription TLV 0x01 (0 primary, 1 secondary), NAS 0x0022 register, 0x005C dual standby preference, 0x007C subscription info, 0x0034 selection preference, WDS data session binding per subscription. Give concrete code changes (patch) so the driver activates every combination generically (including the SIM/SIM case with two physical USIMs, and the case where a card is swapped in at runtime).
3. SIM/SIM specifics: when a second physical SIM is inserted in slot 2, what changes in the slot status (apps count, USIM AID 16 bytes vs eUICC 12 bytes, card state), does 0x0038 session type 2 with [slot 2, USIM AID] work the same, any different GW index, and what is needed on the iOS shim side (cellular.m) for both lines to show and be usable.
4. eSIM profile management: what are the 3 applications on the eUICC, can a profile be enabled/switched over QMI UIM (0x0038 / Send APDU 0x003B / Read Transparent 0x0020) or is an LPA/ES10 path needed, given EID is not readable over QMI.
5. Anything else needed to make both lines actually usable in iOS (calls/SMS/data, line toggles, default line) in each combination.

Take as long as you need; no tool-call or time limit. Return your full reasoning with concrete file/function references and code where useful.
