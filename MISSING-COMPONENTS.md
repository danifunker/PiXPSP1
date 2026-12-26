# Missing components

What Windows XP has that a PiXP card does not, and why. Three lists: what was **left out on purpose**, what has
**no source** to build from, and what **has source and is not built yet**. Made from `build/manifest/files.tsv`
(`tools/gapclass.py` wrote each row's reason; `python3 tools/gapclass.py --list` prints the open work file by
file). This file is in the repository only, not on the cards. Last made 2026-12-25.

## 1. Left out on purpose

Decisions of the owner, each with its date. Nothing here is a fault to fix; a group comes back only if the
owner says so.

| Group | Decision | Files of the manifest |
|---|---|---|
| Windows Media Player and Movie Maker deferred | owner, 2026-11-18 | 54: `asfsipc.dll`, `blackbox.dll`, `cewmdm.dll`, `dlimport.exe`, `drmclien.dll`, `drmstor.dll`, `drmv2clt.dll`, `dxmasf.dll` and 46 more |
| MDAC, Jet and ODBC deferred | owner, 2026-11-18 | 48: `dao360.dll`, `msadce.dll`, `msadcer.dll`, `msadcf.dll`, `msadcfr.dll`, `msadco.dll`, `msadcor.dll`, `msadcs.dll` and 40 more |
| Internet Connection Wizard not built | owner, GUI setup components | 17: `icfgnt5.dll`, `icwconn.dll`, `icwconn1.exe`, `icwconn2.exe`, `icwdial.dll`, `icwdl.dll`, `icwhelp.dll`, `icwphbk.dll` and 9 more |
| HyperTerminal, Phone Dialer and Chat skipped | owner, 2026-11-23 | 9: `avmeter.dll`, `avtapi.dll`, `avwav.dll`, `dialer.exe`, `hticons.dll`, `htrn_jis.dll`, `hypertrm.dll`, `hypertrm.exe` and 1 more |
| IEEE 1394, no such hardware | owner, 2026-11-28 | 7: `1394bus.sys`, `61883.sys`, `avc.sys`, `enum1394.sys`, `nic1394.sys`, `ohci1394.sys`, `sbp2port.sys` |
| optical drives, no such hardware | owner, 2026-11-28 | 5: `changer.sys`, `cinemst2.sys`, `imapi.sys`, `tosdvd.sys`, `vdmindvd.sys` |
| Windows Update excluded | owner, 2026-11-22 | 3: `wuauclt.exe`, `wuaueng.dll`, `wuauserv.dll` |
| 16-bit and DOS support (NTVDM, WOW, Win16 files) | skipped, 2026-11-18 | marked x86-only in the layout, not rows of the manifest |
| 6to4 service (`6to4svc.dll`) on the 32-bit port | skipped, 2026-11-18 | on the ARM64 card |
| Product activation (WPA) | off; `licdll.dll` is a same-export replacement, 2026-11 | — |
| Spider Solitaire | no source anywhere; "nice to have, not now", 2026-11-23 | `spider.exe` |
| Flash, BITS (as GUI setup components) | not built, GUI setup components decision | `swflash.ocx`, `qmgr.dll`, `qmgrprxy.dll` |
| Modern TLS (a GPL schannel replacement) | declined, 2026-12-19: no GPL in the system's own libraries | — |
| .NET / Mono | a sub-project for someone else, 2026-12-24 | — |
| Tecra video driver | excluded, 2026-12-11 | — |
| WIA (scanners and cameras) | left out of the layout on both ports, 2026-11-22 (its files were on ARM64 cards until card 67, never installed) | `wiatwain.ds`, `wiaservc.dll` and the rest of WIA |
| Indexing Service, Message Queuing, UPnP | not decided: nothing of them is built (GAPS.md, 2026-12-25); listed under 3 | — |

Hardware these machines cannot have (drivers for cards and buses of a PC), 204 files:

- sound cards and tuners on PCI or ISA: 63 (`ac97ali.sys`, `ac97sis.sys`, `ac97via.sys`, `aec.sys`, `avcaudio.sys`, `avcstrm.sys` and 57 more)
- multiport serial cards: 38 (`bioprime.bin`, `cxcon.bin`, `cxpbios.bin`, `cxpfep.bin`, `cyclad-z.sys`, `cyclom-y.sys` and 32 more)
- display adapters on PCI or AGP: 25 (`ati.dll`, `ati.sys`, `atiraged.dll`, `atiragem.sys`, `cirrus.dll`, `cirrus.sys` and 19 more)
- SCSI and RAID adapters on PCI: 17 (`adpu160m.sys`, `aic78u2.sys`, `aic78xx.sys`, `dac2w2k.sys`, `dpti2o.sys`, `hpn.sys` and 11 more)
- network adapters on PCI, ISA or PC Card: 13 (`adptsf50.sys`, `atmepvc.sys`, `defpa.sys`, `digiinf.dll`, `digiisdn.sys`, `el90xnd5.sys` and 7 more)
- tape drives: 10 (`4mmdat.sys`, `dlttape.sys`, `exabyte2.sys`, `hpt4qic.sys`, `ltotape.sys`, `mammoth.sys` and 4 more)
- media changers: 9 (`adicvls.sys`, `ddsmc.sys`, `elmsmc.sys`, `nsmmc.sys`, `pnrmc.sys`, `powerfil.sys` and 3 more)
- infrared ports of PCs: 7 (`irclass.dll`, `irenum.sys`, `irmk7.sys`, `irsir.sys`, `irstusb.sys`, `nscirda.sys` and 1 more)
- IDE controllers: 6 (`aliide.sys`, `cmdide.sys`, `intelide.sys`, `pciide.sys`, `toside.sys`, `viaide.sys`)
- serial and parallel cards: 6 (`cyyport.sys`, `cyyports.dll`, `cyzport.sys`, `cyzports.dll`, `dgconfig.dll`, `digiasyn.sys`)
- PC system devices: 4 (`acpi.sys`, `acpiec.sys`, `compbatt.sys`, `isapnp.sys`)
- ACPI batteries: 3 (`batt.dll`, `battc.sys`, `hidbatt.sys`)
- PC Card memory: 2 (`memcard.sys`, `tffsport.sys`)
- x86 processors: 1 (`processr.sys`)

## 2. No source

442 files that no directory of XP's or Server 2003's source tree builds: makers' drivers of the CD's driver
cabinet (scanners, cameras, a few USB devices), COM+, the Distributed Transaction Coordinator, the Adobe Type
Manager font driver, Microsoft Agent's own files, Pinball, and data files. `grep "gap:no source" build/manifest/files.tsv`
names each with the INF that installs it.

Also without source, and for that reason on a card as something else or not at all: Disk Management (the
Logical Disk Manager: `diskpart.exe` is ReactOS's, "Disks" the port's own), the Direct3D 8 screen savers (the
OpenGL ones under their names), `rmcast.sys` (one source file missing).

**Printer data:** 3534 rows are the description files of the CD's inbox printers. They are data, not code: what
is missing is the 120 resource DLLs under 3 and the step that puts both on a card.

## 3. Source in a tree, not built yet

291 files. A directory of a tree names each as its target; none has been tried unless said. Open work.

| Source directory | Files |
|---|---|
| `printscan/print/drivers` | 120: `alpsres.dll`, `br24res.dll`, `br9res.dll`, `brhjres.dll`, `brhlres.dll`, `bul18res.dll`, `bul24res.dll`, `bull9res.dll`, `citohres.dll`, `cn330res.dll` and 110 more |
| `inetsrv/msmq/src` | 15: `mqac.sys`, `mqbkup.exe`, `mqcertui.dll`, `mqgentr.dll`, `mqise.dll`, `mqoa.dll`, `mqoa.tlb`, `mqoa10.tlb`, `mqoa20.tlb`, `mqrtdep.dll` and 5 more |
| `admin/wmi` | 9: `smi2smir.exe`, `smierrsm.dll`, `smierrsy.dll`, `smimsgif.dll`, `snmpcl.dll`, `snmpincl.dll`, `snmpsmir.dll`, `snmpstup.dll`, `snmpthrd.dll` |
| `drivers/wdm/capture` | 9: `atibt829.sys`, `atitunep.sys`, `atitvsnd.sys`, `atixbar.sys`, `msdv.sys`, `philcam1.dll`, `philcam1.sys`, `usbcamd.sys`, `usbcamd2.sys` |
| `drivers/wdm/input` | 8: `gckernel.sys`, `hidgame.sys`, `hidir.sys`, `hidserv.dll`, `hidswvd.sys`, `swpdflt2.dll`, `swpidflt.dll`, `swusbflt.sys` |
| `net/snmp/subagent` | 6: `evntagnt.dll`, `evntcmd.exe`, `evntwin.exe`, `hostmib.dll`, `lmmib2.dll`, `snmpmib.dll` |
| `inetcore/outlookexpress/wabw` | 5: `wab32.dll`, `wab32res.dll`, `wabfind.dll`, `wabimp.dll`, `wabmig.exe` |
| `windows/appcompat` | 5: `acgenral.dll`, `aclayers.dll`, `aclua.dll`, `acspecfc.dll`, `slayerxp.dll` |
| `enduser/windows.com` | 4: `cdm.dll`, `iuctl.dll`, `iuengine.dll`, `wupdmgr.exe` |
| `net/tapi/skywalker` | 4: `h323.tsp`, `h323msp.dll`, `hidphone.tsp`, `ipconf.tsp` |
| `net/tcpip/services` | 4: `iprip.dll`, `lpdsvc.dll`, `simptcp.dll`, `tftpd.exe` |
| `printscan/wia/kernel` | 4: `qv2kux.sys`, `scsiscan.sys`, `serscan.sys`, `usbscan.sys` |
| `inetsrv/iis/svcs` | 3: `clusiis4.dll`, `imsinsnt.dll`, `smtpsvc.dll` |
| `net/dhcp/server` | 3: `binlsvc.dll`, `dhcpsapi.dll`, `dsauth.dll` |
| `net/tapi/sp` | 3: `kmddsp.tsp`, `ndptsp.tsp`, `remotesp.tsp` |
| `admin/services` | 2: `qmgr.dll`, `qmgrprxy.dll` |
| `base/fs` | 2: `rsfsaps.dll`, `rsnotify.exe` |
| `com/rpc` | 2: `locator.exe`, `rpcns4.dll` |
| `com/winole` | 2: `olecli32.dll`, `olesvr32.dll` |
| `drivers/video/ms` | 2: `modex.dll`, `vga.dll` |
| `inetcore/outlookexpress/inetcomm` | 2: `inetcomm.dll`, `inetres.dll` |
| `net/rras/cm` | 2: `ccfgnt.dll`, `cmmon32.exe` |
| `net/rras/ip` | 2: `ipnat.sys`, `ipnathlp.dll` |
| `net/rras/netsh` | 2: `ipxmontr.dll`, `ipxpromn.dll` |
| `windows/netdde` | 2: `nddenb32.dll`, `netdde.exe` |
| `admin/darwin` | 1: `msiregmv.exe` |
| `base/boot` | 1: `kd1394.dll` |
| `base/busdrv` | 1: `oprghdlr.sys` |
| `base/crts` | 1: `msvcrt40.dll` |
| `base/headless` | 1: `watcher.exe` |
| `base/ntsetup` | 1: `osuninst.dll` |
| `base/remoteboot` | 1: `cleanri.exe` |
| `drivers/dot4/dot4usb` | 1: `dot4usb.sys` |
| `drivers/input/mouser` | 1: `sermouse.sys` |
| `drivers/input/pnpi8042` | 1: `i8042prt.sys` |
| `drivers/net/ms` | 1: `ne2000.sys` |
| `drivers/smartcrd/bulltlp3` | 1: `bulltlp3.sys` |
| `drivers/smartcrd/cmbp0` | 1: `cmbp0wdm.sys` |
| `drivers/smartcrd/gempc430` | 1: `grclass.sys` |
| `drivers/smartcrd/gpr400` | 1: `gpr400.sys` |
| `drivers/smartcrd/lit220` | 1: `lit220p.sys` |
| `drivers/smartcrd/pscr` | 1: `pscr.sys` |
| `drivers/smartcrd/sccmn50m` | 1: `sccmn50m.sys` |
| `drivers/smartcrd/sccmusbm` | 1: `sccmusbm.sys` |
| `drivers/smartcrd/scmstcs` | 1: `scmstcs.sys` |
| `drivers/smartcrd/stcusb` | 1: `stcusb.sys` |
| `drivers/storage/ide` | 1: `pciidex.sys` |
| `drivers/storage/ramdisk` | 1: `ramdisk.sys` |
| `drivers/storage/scsiprnt` | 1: `scsiprnt.sys` |
| `drivers/wdm/usb` | 1: `usbser.sys` |
| `inetcore/mshtml/src` | 1: `dxtrans.dll` |
| `inetcore/outlookexpress/acctres` | 1: `acctres.dll` |
| `inetcore/outlookexpress/directdb` | 1: `directdb.dll` |
| `inetcore/outlookexpress/import` | 1: `oeimport.dll` |
| `inetcore/outlookexpress/mailnews` | 1: `msoe.dll` |
| `inetcore/outlookexpress/migrate` | 1: `oemig50.exe` |
| `inetcore/outlookexpress/msoeacct` | 1: `msoeacct.dll` |
| `inetcore/outlookexpress/msoeres` | 1: `msoeres.dll` |
| `inetcore/outlookexpress/msoert` | 1: `msoert2.dll` |
| `inetcore/outlookexpress/oemiglib` | 1: `oemiglib.dll` |
| `inetcore/outlookexpress/setup` | 1: `setup50.exe` |
| `inetcore/outlookexpress/shell` | 1: `msimn.exe` |
| `inetsrv/iis/ui` | 1: `ism.dll` |
| `inetsrv/intlwb/enu` | 1: `langwrbk.dll` |
| `inetsrv/query/apps` | 1: `webhits.dll` |
| `inetsrv/query/ciodm` | 1: `ciodm.dll` |
| `inetsrv/query/query` | 1: `query.dll` |
| `inetsrv/query/web` | 1: `ixsso.dll` |
| `multimedia/directx/dplay` | 1: `dplay.dll` |
| `multimedia/directx/dxvb` | 1: `dx8vb.dll` |
| `multimedia/dshow/filters` | 1: `encdec.dll` |
| `multimedia/dshow/filters.ks` | 1: `dvdplay.exe` |
| `multimedia/dshow/guidestore` | 1: `psisload.dll` |
| `multimedia/dshow/vidctl` | 1: `msvidctl.dll` |
| `multimedia/media/dplayx` | 1: `dplayx.dll` |
| `multimedia/opengl/mcd` | 1: `mcdsrv32.dll` |
| `net/irda/comm` | 1: `msircomm.sys` |
| `net/irda/irftp` | 1: `irftp.exe` |
| `net/irda/irmon` | 1: `irmon.dll` |
| `net/irda/irprops` | 1: `irprops.cpl` |
| `net/irda/rasirda` | 1: `rasirda.sys` |
| `net/irda/sys` | 1: `irda.sys` |
| `net/irda/winsock` | 1: `wshirda.dll` |
| `net/qos/psched` | 1: `ippromon.dll` |
| `net/rndis/rndismp` | 1: `rndismp.sys` |
| `net/rras/mprmsg` | 1: `mprmsg.dll` |
| `net/rras/ras` | 1: `rasmans.dll` |
| `net/snmp/manager` | 1: `snmptrap.exe` |
| `net/snmp/newagent` | 1: `snmp.exe` |
| `net/tapi/litesabr` | 1: `dxmrtp.dll` |
| `net/unimodem/src` | 1: `modem.sys` |
| `sdktools/debuggers` | 1: `dbgeng.dll` |
| `shell/ext` | 1: `diskcopy.dll` |
| `shell/osshell` | 1: `sysinv.dll` |
