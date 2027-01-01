' fwcom.vbs: the firewall's programming interface (HNetCfg.FwMgr, ported/net/homenet/config/dll/fwcom.cpp)
' exercised from a script: every object, the lists, what goes to the registry. Writes C:\t\fw1.out; a line
' that starts with ERR is a failure. It resets the policy (RestoreDefaults) and leaves file sharing and
' Remote Desktop let in: for a test computer.   cscript //nologo fwcom.vbs
On Error Resume Next
Set fso = CreateObject("Scripting.FileSystemObject")
Set o = fso.CreateTextFile("C:\t\fw1.out", True)
Sub L(s)
  o.WriteLine s
End Sub
Sub E(what)
  If Err.Number <> 0 Then
    L "ERR " & what & ": " & Hex(Err.Number) & " " & Err.Description
    Err.Clear
  End If
End Sub
Set m = CreateObject("HNetCfg.FwMgr") : E "create mgr"
L "profile type " & m.CurrentProfileType : E "type"
Set p = m.LocalPolicy.CurrentProfile : E "profile"
L "enabled " & p.FirewallEnabled & " noexc " & p.ExceptionsNotAllowed & " nonotify " & p.NotificationsDisabled & " type " & p.Type : E "flags"
m.RestoreDefaults : E "restore"
L "apps " & p.AuthorizedApplications.Count : E "appcount"
For Each a In p.AuthorizedApplications
  L "  app [" & a.Name & "] [" & a.ProcessImageFileName & "] on=" & a.Enabled & " scope=" & a.Scope & " addrs=" & a.RemoteAddresses
Next
E "appenum"
Set port = CreateObject("HNetCfg.FwOpenPort") : E "create port"
port.Name = "Test web" : port.Port = 8080 : port.Protocol = 6 : E "port props"
p.GloballyOpenPorts.Add port : E "add port"
Set port = CreateObject("HNetCfg.FwOpenPort")
port.Name = "Test udp" : port.Port = 5000 : port.Protocol = 17 : port.Scope = 1 : E "port2 props"
p.GloballyOpenPorts.Add port : E "add port2"
L "ports " & p.GloballyOpenPorts.Count
For Each x In p.GloballyOpenPorts
  L "  port [" & x.Name & "] " & x.Port & "/" & x.Protocol & " on=" & x.Enabled & " scope=" & x.Scope & " addrs=" & x.RemoteAddresses & " builtin=" & x.BuiltIn
Next
E "portenum"
Set x = p.GloballyOpenPorts.Item(8080, 6) : E "item"
x.RemoteAddresses = "192.168.1.0/255.255.255.0,10.0.0.5" : E "set addrs"
x.Enabled = False : E "disable"
Set x = p.GloballyOpenPorts.Item(8080, 6)
L "after: on=" & x.Enabled & " scope=" & x.Scope & " addrs=" & x.RemoteAddresses
x.RemoteAddresses = "rubbish" : L "bad scope gives " & Hex(Err.Number) : Err.Clear
Set app = CreateObject("HNetCfg.FwAuthorizedApplication") : E "create app"
app.Name = "Notepad" : app.ProcessImageFileName = "C:\WINDOWS\notepad.exe" : E "app props"
p.AuthorizedApplications.Add app : E "add app"
L "apps " & p.AuthorizedApplications.Count
Set a = p.AuthorizedApplications.Item("%windir%\NOTEPAD.EXE") : E "app item by other spelling"
L "  found [" & a.Name & "] on=" & a.Enabled
For Each s In p.Services
  L "  service [" & s.Name & "] type=" & s.Type & " on=" & s.Enabled & " scope=" & s.Scope & " custom=" & s.Customized & " ports=" & s.GloballyOpenPorts.Count
Next
E "services"
Set s = p.Services.Item(0) : s.Enabled = True : E "enable file and print"
Set s = p.Services.Item(2) : s.Enabled = True : E "enable rdp"
For Each s In p.Services
  L "  service [" & s.Name & "] on=" & s.Enabled & " scope=" & s.Scope & " addrs=" & s.RemoteAddresses & " custom=" & s.Customized
Next
For Each x In p.GloballyOpenPorts
  L "  port [" & x.Name & "] " & x.Port & "/" & x.Protocol & " on=" & x.Enabled & " addrs=" & x.RemoteAddresses & " builtin=" & x.BuiltIn
Next
Set ic = p.IcmpSettings : L "echo " & ic.AllowInboundEchoRequest : ic.AllowInboundEchoRequest = True : L "echo " & ic.AllowInboundEchoRequest : E "icmp"
Set ra = p.RemoteAdminSettings : L "remote admin " & ra.Enabled & " " & ra.RemoteAddresses : E "radmin"
Dim al, rs
m.IsPortAllowed "", 2, 3389, "", 6, al, rs : L "3389 allowed=" & al & " restricted=" & rs : E "isport"
m.IsPortAllowed "", 2, 445, "", 6, al, rs : L "445 allowed=" & al & " restricted=" & rs
m.IsPortAllowed "", 2, 8080, "", 6, al, rs : L "8080 allowed=" & al & " restricted=" & rs
m.IsPortAllowed "C:\windows\notepad.exe", 2, 999, "", 6, al, rs : L "notepad 999 allowed=" & al & " restricted=" & rs
m.IsIcmpTypeAllowed 2, "", 8, al, rs : L "icmp 8 allowed=" & al : E "isicmp"
p.AuthorizedApplications.Remove "C:\WINDOWS\notepad.exe" : E "remove app"
p.GloballyOpenPorts.Remove 5000, 17 : E "remove port"
L "end: apps " & p.AuthorizedApplications.Count & " ports " & p.GloballyOpenPorts.Count
o.Close
