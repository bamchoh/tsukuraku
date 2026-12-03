# TEMPORARY (removed before the merge): which way of giving WebView2 the debugging port works on the CI runner
$exe = Join-Path $PSScriptRoot "..\..\..\build\bin\hml_designer.exe"
$proj = Join-Path $PSScriptRoot "..\..\..\projects\demo\project.json"
$id = [Security.Principal.WindowsIdentity]::GetCurrent()
"user: $($id.Name)  elevated: $((New-Object Security.Principal.WindowsPrincipal $id).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator))  session: $((Get-Process -Id $PID).SessionId)"
"os: $((Get-CimInstance Win32_OperatingSystem).Caption)"

function Probe($name, $port, [scriptblock]$before, [scriptblock]$after) {
    $appdata = Join-Path $env:TEMP ("probe-" + $name)
    New-Item -ItemType Directory -Force $appdata | Out-Null
    $old = $env:APPDATA
    $env:APPDATA = $appdata
    & $before
    $p = Start-Process -FilePath $exe -ArgumentList "`"$proj`"" -PassThru
    Start-Sleep -Seconds 15
    $answer = "no answer"
    try { $answer = (Invoke-WebRequest -UseBasicParsing "http://127.0.0.1:$port/json/version" -TimeoutSec 5).Content -replace "\s+", " " } catch { $answer = "no answer: $($_.Exception.Message)" }
    $cmd = (Get-CimInstance Win32_Process -Filter "Name='msedgewebview2.exe'" | Where-Object { $_.ParentProcessId -eq $p.Id }).CommandLine
    "==== $name (port $port): $answer"
    "     browser: $cmd"
    Stop-Process -Id $p.Id -Force
    Start-Sleep -Seconds 2
    & $after
    $env:APPDATA = $old
}

$key = "Software\Policies\Microsoft\Edge\WebView2\AdditionalBrowserArguments"
Probe "env" 9401 { $env:WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS = "--remote-debugging-port=9401" } { Remove-Item Env:WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS }
Probe "env-other-flag" 9402 { $env:WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS = "--disable-gpu --hml-probe=1" } { Remove-Item Env:WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS }
Probe "hkcu" 9403 { New-Item -Force "HKCU:\$key" | Out-Null; Set-ItemProperty "HKCU:\$key" -Name "hml_designer.exe" -Value "--remote-debugging-port=9403" } { Remove-Item -Recurse -Force "HKCU:\$key" }
Probe "hklm" 9404 { New-Item -Force "HKLM:\$key" | Out-Null; Set-ItemProperty "HKLM:\$key" -Name "hml_designer.exe" -Value "--remote-debugging-port=9404" } { Remove-Item -Recurse -Force "HKLM:\$key" }
Probe "env-ipv4" 9405 { $env:WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS = "--remote-debugging-port=9405 --remote-debugging-address=127.0.0.1 --remote-allow-origins=*" } { Remove-Item Env:WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS }
exit 0
