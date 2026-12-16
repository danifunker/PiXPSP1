On Error Resume Next
Set f = CreateObject("Scripting.FileSystemObject")
Set o = f.CreateTextFile("c:\wsh.txt", True)
Sub R(n) : o.WriteLine n & ": " & Err.Number & " " & Err.Description : Err.Clear : End Sub
Set s = CreateObject("WScript.Shell") : R "create shell"
x = s.ExpandEnvironmentStrings("%windir%") : R "expand=" & x
x = s.RegRead("HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProductName") : R "regread=" & x
s.RegWrite "HKCU\Software\PiXPTest\v", "abc", "REG_SZ" : R "regwrite"
x = s.RegRead("HKCU\Software\PiXPTest\v") : R "regread2=" & x
Set d = CreateObject("Scripting.Dictionary") : d.Add "a", 1 : R "dict=" & d.Count
x = WScript.FullName : R "host=" & x
Set n = CreateObject("WScript.Network") : R "network=" & n.ComputerName
x = s.Run("cmd /c echo ran > c:\wshrun.txt", 0, True) : R "run=" & x
Set fo = f.GetFolder("c:\windows\system32\drivers") : R "files=" & fo.Files.Count
o.Close
WScript.Echo "done"
