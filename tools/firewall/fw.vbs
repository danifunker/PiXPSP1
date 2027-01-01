' fw.vbs: one change of the firewall's policy, for tests (tools/firewall/probe.py looks from outside).
'   cscript //nologo fw.vbs defaults | fileprint | nofileprint | scope LIST | off | on | noexc 0|1 | port N | echo 0|1 | app PATH
Set m = CreateObject("HNetCfg.FwMgr")
Set p = m.LocalPolicy.CurrentProfile
Select Case WScript.Arguments(0)
Case "defaults"
  m.RestoreDefaults
Case "fileprint"
  p.Services.Item(0).Enabled = True
Case "nofileprint"
  p.Services.Item(0).Enabled = False
Case "scope"
  p.Services.Item(0).RemoteAddresses = WScript.Arguments(1)
Case "off"
  p.FirewallEnabled = False
Case "on"
  p.FirewallEnabled = True
Case "noexc"
  p.ExceptionsNotAllowed = (WScript.Arguments(1) = "1")
Case "port"
  Set o = CreateObject("HNetCfg.FwOpenPort") : o.Name = "t" : o.Port = CLng(WScript.Arguments(1)) : o.Protocol = 6 : p.GloballyOpenPorts.Add o
Case "echo"
  p.IcmpSettings.AllowInboundEchoRequest = (WScript.Arguments(1) = "1")
Case "app"
  Set a = CreateObject("HNetCfg.FwAuthorizedApplication") : a.Name = "t" : a.ProcessImageFileName = WScript.Arguments(1) : p.AuthorizedApplications.Add a
End Select
