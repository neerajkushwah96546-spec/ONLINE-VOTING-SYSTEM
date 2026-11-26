Set shell = CreateObject("WScript.Shell")
project = CreateObject("Scripting.FileSystemObject").GetParentFolderName(WScript.ScriptFullName)
shell.CurrentDirectory = project
shell.Run Chr(34) & project & "\run-server.cmd" & Chr(34), 0, False
