# Copies the DLLs the game needs from MSYS2 mingw64 to this folder, so the exe
# runs on a double-click no matter what is on PATH.
# Run again after updating SDL2 in MSYS2.
$bin = 'C:\msys64\mingw64\bin'
$queue = New-Object System.Collections.Queue
# SDL3.dll is loaded by SDL2.dll at runtime, so it isn't in the import list
'SDL2.dll', 'SDL2_image.dll', 'SDL2_ttf.dll', 'SDL3.dll', 'libcurl-4.dll', 'libcjson-1.dll' | ForEach-Object { $queue.Enqueue($_) }
$seen = @{}

while ($queue.Count -gt 0) {
    $dll = $queue.Dequeue()
    # Anything not in mingw64 is a Windows system DLL
    if ($seen[$dll] -or -not (Test-Path "$bin\$dll")) { continue }
    $seen[$dll] = $true
    Copy-Item "$bin\$dll" $PSScriptRoot -Force -ErrorAction Stop
    & "$bin\objdump.exe" -p "$bin\$dll" |
        Select-String 'DLL Name: (\S+)' |
        ForEach-Object { $queue.Enqueue($_.Matches[0].Groups[1].Value) }
}
Write-Output "Copied $($seen.Count) DLLs to $PSScriptRoot"
