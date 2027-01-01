Pudding dual19 experimental mapping probe, base e64db4b36a4117e9911c957c922a68128dada86b
Apply dual19.patch and neutral-label.patch from repository root or use the included patched snapshots directly. Copy the driver into the actual kernel inputs as mpss.c. The new name is an experimental label. No device build or flashing was performed.

Remove modem_sim_slot=2 and modem_sim_probe_off. Preserve the existing cell=1 boot setup. Keep a working recovery path. Mapping writes can disrupt service and may persist into Android.
1. modem_map=1 modem_data_off=1 ims=0
   Read-only UIM mapping probe. Expect caps c (62+63), supported 38=1, pair 12, apps 2/3, both USIM0 state 7. Check the detailed logs. Mode 1 suppresses ordinary UIM provisioning.
2. modem_map=2 modem_data_off=1 ims=0
   Request [2,1] once if needed. Read back 63 and 2f, provision only unassigned sessions. Require pair 21 apps 3/2 GW 0000/0100, both READY, then distinct fresh NAS observations. AID and ICCID are not printed by the new map worker. Existing raw driver diagnostics may contain identifiers. Redact before sharing.
3. modem_map=4 with normal data settings only if the swap persisted. This verifies the already configured state and does no UIM writes. It does not gate WDS startup or select a data subscription. Do not rely on it to prevent charges.
4. modem_map=3 modem_data_off=1 ims=0 requests [1,2] under the same two-card checks. Verify pair 12 before booting the baseline. This is not guaranteed recovery for a missing slot. Never alternate writes on timeouts. First use mode 1 to inspect.
No modem_map uses legacy behavior. Summary step 6 means read-only inspection complete, 5 means UIM verified, 91-94 mean stopped at inspection, switch, primary activation or secondary activation respectively. Pair/GW are last observations, not proof of current mapping after an error. 65535/65535 on an unsent provisioning request is a sentinel.
Mock validation: gcc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -no-pie map-test.c -o /tmp/map-test && /tmp/map-test
This exercises extracted mapping code with synthetic QMI replies only. It does not exercise kernel scheduling, NAS, hardware or the Objective-C shim.
Wire references: https://github.com/os-vector/wire-os/tree/master/qmi/services
user_identity_module_v01.{h,c} switch_slot_ext, get_physical_slot_mapping, change_provisioning_session
network_access_service_v01.{h,c} bind_subscription, get_dual_standby_pref, get_system_selection_preference
