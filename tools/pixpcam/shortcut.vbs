' Makes the Start menu entry of Camera Settings (camset.exe in system32) for all users.
Set Shell = CreateObject("WScript.Shell")
Set Link = Shell.CreateShortcut(Shell.ExpandEnvironmentStrings("%ALLUSERSPROFILE%") & "\Start Menu\Programs\Camera Settings.lnk")
Link.TargetPath = Shell.ExpandEnvironmentStrings("%SystemRoot%") & "\system32\camset.exe"
Link.Description = "The camera's picture, with its colour, brightness and contrast"
Link.Save
WScript.Echo "Camera Settings: Start menu entry made"
