<#
.SYNOPSIS
    Baut ZintixRobRun und schickt die neue Datei in einen Discord-Kanal.

.DESCRIPTION
    Aufsatz auf publish.ps1 (das baut und zippt bereits). Dieses Skript
    entscheidet nur, OB gebaut und OB gepostet werden muss:

      1. Quell-Hash  -- hat sich am Code nichts geaendert, wird nicht gebaut.
      2. publish.ps1 -- baut Release|x64 und legt EXE, DLLs, maps und BVH ab.
      3. Binaer-Hash -- ist die EXE Byte fuer Byte dieselbe wie beim letzten
                        Posten, geht nichts in den Kanal.  Kein Spam.
      4. Upload      -- Zip, wenn es unter das Groessenlimit passt, sonst die
                        EXE allein.

    Der Webhook steht NICHT in diesem Skript.  Er kommt aus der
    Umgebungsvariablen ZINTIX_DISCORD_WEBHOOK oder, falls die leer ist, aus
    _upload\webhook.txt (eine Zeile).  Diese Datei gehoert nicht ins Git.

.PARAMETER Install
    Legt eine Windows-Aufgabe an: einmal bei der Anmeldung, danach alle 30
    Minuten.  Danach laeuft alles ohne dein Zutun.

.PARAMETER Uninstall
    Entfernt diese Aufgabe wieder.

.PARAMETER Force
    Baut und postet auch dann, wenn sich nichts geaendert hat.

.PARAMETER Note
    Zusatztext fuer die Discord-Nachricht, z.B. "ESP-Fix".
#>
param(
    [switch]$Install,
    [switch]$Uninstall,
    [switch]$Force,
    [string]$Note = "",
    [int]$MaxUploadMB = 8,
    [string]$ChannelId = "1574117081832497162"
)

$ErrorActionPreference = "Stop"
$Root       = $PSScriptRoot
$TaskName   = "Zintix Build und Discord"
$UploadDir  = Join-Path $Root "_upload"
$StateDir   = Join-Path $UploadDir ".state"
$SrcHashOld = Join-Path $StateDir "src.sha256"
$BinHashOld = Join-Path $StateDir "bin.sha256"
$PublishDir = Join-Path $Root "Build\Release\ZintixRobRun"
$Exe        = Join-Path $PublishDir "ZintixRobRun.exe"
$Zip        = Join-Path $UploadDir "ZintixRobRun.zip"

New-Item -ItemType Directory -Force -Path $StateDir | Out-Null
$RunLog = Join-Path $StateDir "run.log"

# Ein geplanter Lauf hat keine Konsole, die jemand sieht.  Ohne Protokoll waere
# ein Fehlschlag voellig unsichtbar -- genau das, was man bei Automatik nicht
# will.  Die Datei wird bei 200 KB gekappt.
function Log($m) {
    try {
        if ((Test-Path $RunLog) -and (Get-Item $RunLog).Length -gt 200KB) {
            $keep = Get-Content $RunLog -Tail 200
            Set-Content -Path $RunLog -Value $keep
        }
        Add-Content -Path $RunLog -Value ("[{0}] {1}" -f (Get-Date -Format "yyyy-MM-dd HH:mm:ss"), $m)
    } catch { }
}

function Say($m, $c = "Cyan") { Write-Host "[zintix] $m" -ForegroundColor $c; Log $m }

# Ein geplanter Lauf hat niemanden, der eine Fehlermeldung liest.  Erst ins
# Protokoll, dann darf das Skript enden.
trap { Log ("FEHLER: " + $_.Exception.Message); break }

function New-RepeatTrigger {
    # Ohne RepetitionDuration setzt Windows die Dauer auf einen Tag; MaxValue
    # heisst in der Aufgabenplanung "unbegrenzt".  Manche Builds lehnen das ab.
    try {
        return New-ScheduledTaskTrigger -Once -At (Get-Date).AddMinutes(2) `
            -RepetitionInterval (New-TimeSpan -Minutes 30) `
            -RepetitionDuration ([TimeSpan]::MaxValue)
    }
    catch {
        return New-ScheduledTaskTrigger -Once -At (Get-Date).AddMinutes(2) `
            -RepetitionInterval (New-TimeSpan -Minutes 30) `
            -RepetitionDuration (New-TimeSpan -Days 9999)
    }
}

# ---- Aufgabe an- bzw. abmelden ---------------------------------------------
if ($Uninstall) {
    Unregister-ScheduledTask -TaskName $TaskName -Confirm:$false -ErrorAction SilentlyContinue
    Say "Aufgabe entfernt." "Yellow"; return
}
if ($Install) {
    $action = New-ScheduledTaskAction -Execute "powershell.exe" `
        -Argument ('-NoProfile -ExecutionPolicy Bypass -File "{0}"' -f $PSCommandPath) `
        -WorkingDirectory $Root
    $atLogon = New-ScheduledTaskTrigger -AtLogOn
    # Ohne RepetitionDuration setzt Windows die Dauer auf einen Tag -- die
    # Wiederholung waere nach 24 Stunden stillschweigend ausgelaufen.
    # MaxValue bedeutet in der Aufgabenplanung "unbegrenzt".
    $every30 = New-RepeatTrigger
    $settings = New-ScheduledTaskSettingsSet -StartWhenAvailable `
        -DontStopIfGoingOnBatteries -AllowStartIfOnBatteries `
        -ExecutionTimeLimit (New-TimeSpan -Hours 1)
    Register-ScheduledTask -TaskName $TaskName -Action $action `
        -Trigger $atLogon, $every30 -Settings $settings -RunLevel Highest -Force | Out-Null
    Say "Aufgabe '$TaskName' angelegt: bei Anmeldung und alle 30 Minuten (unbegrenzt)." "Green"

    # Gleich einmal loslaufen lassen, damit kein Handgriff mehr noetig ist.
    try {
        Start-ScheduledTask -TaskName $TaskName
        Say "Erster Lauf gestartet; Protokoll: $RunLog" "Green"
    }
    catch {
        Say "Aufgabe angelegt, Startversuch fehlgeschlagen: $($_.Exception.Message)" "Yellow"
    }
    Say "Zum Entfernen:  .\publish-discord.ps1 -Uninstall"
    return
}

# ---- Zugang: Bot-Token (mit Channel-ID) oder Webhook -----------------------
# Beides steht NICHT hier drin.  Token:   _upload\bot-token.txt
#                                Webhook: _upload\webhook.txt
function Read-Secret($envName, $fileName) {
    $v = [Environment]::GetEnvironmentVariable($envName)
    if ($v) { return $v.Trim() }
    $f = Join-Path $UploadDir $fileName
    if (Test-Path $f) { return (Get-Content $f -First 1).Trim() }
    return ""
}

$token = Read-Secret "ZINTIX_DISCORD_TOKEN" "bot-token.txt"
$hook  = Read-Secret "ZINTIX_DISCORD_WEBHOOK" "webhook.txt"

if ($token) {
    if ($ChannelId -notmatch '^\d{17,20}$') { throw "ChannelId '$ChannelId' sieht nicht wie eine Discord-ID aus." }
    $mode = "bot"
    $url  = "https://discord.com/api/v10/channels/$ChannelId/messages"
}
elseif ($hook) {
    if ($hook -notmatch '^https://(discord\.com|discordapp\.com)/api/webhooks/') {
        throw "Das sieht nicht wie eine Discord-Webhook-URL aus."
    }
    $mode = "webhook"
    $url  = $hook
}
else {
    throw @"
Kein Zugang hinterlegt.  Eins von beidem anlegen:
  _upload\bot-token.txt   Token deines Bots  -> postet in Kanal $ChannelId
  _upload\webhook.txt     Webhook-URL        -> postet in dessen Kanal
"@
}

# ---- 0. Selbstreparatur der eigenen Aufgabe --------------------------------
# Eine aeltere Fassung registrierte die Wiederholung ohne Dauerangabe; Windows
# begrenzt sie dann auf einen Tag und hoert danach lautlos auf.  Das korrigiert
# sich hier beim naechsten geplanten Lauf von selbst, ohne Zutun.
try {
    $task = Get-ScheduledTask -TaskName $TaskName -ErrorAction Stop
    $limited = $false
    foreach ($trg in $task.Triggers) {
        if ($trg.Repetition -and $trg.Repetition.Interval -and $trg.Repetition.Duration) {
            $limited = $true
        }
    }
    if ($limited) {
        Set-ScheduledTask -TaskName $TaskName `
            -Trigger @((New-ScheduledTaskTrigger -AtLogOn), (New-RepeatTrigger)) | Out-Null
        Say "Wiederholungsdauer war begrenzt und wurde auf unbegrenzt gesetzt." "Yellow"
    }
}
catch { }

# ---- 1. Hat sich am Quellcode etwas geaendert? -----------------------------
function Get-SourceHash {
    $files = Get-ChildItem (Join-Path $Root "ZintixRobRun") -Recurse -File `
        -Include *.cpp, *.h, *.hpp, *.vcxproj | Sort-Object FullName
    $sha = [System.Security.Cryptography.SHA256]::Create()
    $ms = New-Object System.IO.MemoryStream
    foreach ($f in $files) {
        $b = [Text.Encoding]::UTF8.GetBytes($f.FullName + $f.Length + $f.LastWriteTimeUtc.Ticks)
        $ms.Write($b, 0, $b.Length)
    }
    $ms.Position = 0
    -join ($sha.ComputeHash($ms) | ForEach-Object { $_.ToString("x2") })
}

$srcNow = Get-SourceHash
$srcWas = if (Test-Path $SrcHashOld) { (Get-Content $SrcHashOld -Raw).Trim() } else { "" }

if (-not $Force -and $srcNow -eq $srcWas -and (Test-Path $Exe)) {
    Say "Quellcode unveraendert, kein Build." "DarkGray"; return
}

# ---- 2. bauen ---------------------------------------------------------------
Say "Baue..."
& (Join-Path $Root "publish.ps1") -NoOpen
if ($LASTEXITCODE -ne 0) { throw "Build fehlgeschlagen (Exit $LASTEXITCODE). Nichts gepostet." }
if (-not (Test-Path $Exe)) { throw "Build hat '$Exe' nicht erzeugt." }
Set-Content -Path $SrcHashOld -Value $srcNow -NoNewline

# ---- 3. ist die Binaerdatei wirklich neu? ----------------------------------
$binNow = (Get-FileHash $Exe -Algorithm SHA256).Hash
$binWas = if (Test-Path $BinHashOld) { (Get-Content $BinHashOld -Raw).Trim() } else { "" }
if (-not $Force -and $binNow -eq $binWas) {
    Say "EXE identisch zur letzten geposteten Version, nichts gesendet." "DarkGray"; return
}

# ---- 4. Was laedt man hoch? -------------------------------------------------
$artifact = $Exe
if ((Test-Path $Zip) -and ((Get-Item $Zip).Length -le $MaxUploadMB * 1MB)) { $artifact = $Zip }
$item = Get-Item $artifact
$sizeMB = [math]::Round($item.Length / 1MB, 1)
if ($item.Length -gt $MaxUploadMB * 1MB) {
    throw ("{0} ist {1} MB und damit ueber dem Limit von {2} MB." -f $item.Name, $sizeMB, $MaxUploadMB)
}

$stamp = Get-Date -Format "yyyy-MM-dd HH:mm"
$short = $binNow.Substring(0, 12).ToLower()
$lines = @("**ZintixRobRun** $stamp", "Datei: ``$($item.Name)`` ($sizeMB MB)", "SHA256: ``$short...``")
if ($Note) { $lines += "Hinweis: $Note" }
if ($artifact -eq $Exe) { $lines += "_Nur die EXE; die DLLs daneben haben sich nicht geaendert._" }
$payload = @{ content = ($lines -join "`n") } | ConvertTo-Json -Compress

$curl = Join-Path $env:SystemRoot "System32\curl.exe"
if (-not (Test-Path $curl)) { throw "curl.exe nicht gefunden (ab Windows 10 1803 dabei)." }

$ziel = if ($mode -eq "bot") { "Kanal $ChannelId" } else { "Webhook" }
Say ("Sende {0} ({1} MB) -> {2}" -f $item.Name, $sizeMB, $ziel)

# Der Bot-Token darf nicht als Argument uebergeben werden: Argumente sind
# prozessweit sichtbar.  curl liest den Header daher aus einer Datei, die
# gleich danach wieder verschwindet.
# Das JSON darf nicht als Argument uebergeben werden: PowerShell zerlegt die
# darin enthaltenen Anfuehrungszeichen beim Aufruf eines externen Programms,
# und curl bekommt ungueltiges JSON (Discord antwortet dann mit HTTP 400).
# curl liest den Feldwert daher aus einer Datei -- "=<" statt "=".
$cfg = $null
$payloadFile = $null
try {
    $payloadFile = Join-Path $env:TEMP ("zintix-" + [guid]::NewGuid().ToString("N") + ".json")
    [IO.File]::WriteAllText($payloadFile, $payload, (New-Object Text.UTF8Encoding $false))

    $curlArgs = @("-s", "-S", "-w", "%{http_code}", "-X", "POST", "-H", "Expect:",
              "-F", ("payload_json=<{0};type=application/json" -f $payloadFile),
              "-F", ("file1=@{0}" -f $item.FullName))
    if ($mode -eq "bot") {
        $cfg = Join-Path $env:TEMP ("zintix-" + [guid]::NewGuid().ToString("N") + ".curl")
        Set-Content -Path $cfg -Value ('header = "Authorization: Bot {0}"' -f $token) -Encoding ASCII
        $curlArgs = @("--config", $cfg) + $curlArgs
    }
    $out = & $curl @curlArgs $url 2>&1
}
finally {
    foreach ($tmp in @($cfg, $payloadFile)) {
        if ($tmp -and (Test-Path $tmp)) { Remove-Item $tmp -Force -ErrorAction SilentlyContinue }
    }
}
$code = ($out | Select-Object -Last 1) -replace '[^0-9]', ''

if ($code -eq "200" -or $code -eq "204") {
    Set-Content -Path $BinHashOld -Value $binNow -NoNewline
    Say "Gepostet." "Green"
}
else {
    throw "Discord hat mit HTTP $code geantwortet. Hash nicht gespeichert, naechster Lauf versucht es erneut.`n$out"
}
