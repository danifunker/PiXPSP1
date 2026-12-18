# scripts/drivers

Device and driver bring-up: the device tree, failing I/O requests, object names, a repeatable test run.

Every shell script sources `scripts/common.sh` for its paths (`$PIXP_BUILD`, `$PIXP_LOGS`, ...) and names its
usage in its first comment lines.

| Script | What it does | Why it was written |
|---|---|---|
| `devtree.gdb` | The Plug and Play device tree at a stop: state, flags, problem, instance path, service. | Why a device did not start, before any Device Manager could show it. |
| `irp.py` | Logs the I/O requests that fail in chosen drivers. | The WDM audio stack bring-up. |
| `obnames.sh` | The object names opened and created during a run of the kernel test. | Which device or symbolic link a driver failed to find. |
| `runt.sh` | Copies a numbered test script to the guest, boots, logs on, runs it, screenshots and fetches its output. | Repeatable driver tests (audio) on the ARM64 virtual machine; its gdb-attached variants (runt2 to runt4) were not kept. |
