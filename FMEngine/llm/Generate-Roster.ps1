#requires -Version 7.0
param(
    [Parameter(Mandatory)] [string] $OutputPath,
    [uint32] $Seed = 35
)
$ErrorActionPreference = 'Stop'
$model = 'qwen3.5:0.8b'
$tool = Join-Path $PSScriptRoot '../build/Release/fm_roster.exe'
if (!(Test-Path -LiteralPath $tool)) { throw 'Önce FMEngine/derle.ps1 ile kadro aracını derleyin.' }
$template = @(& $tool template $Seed)
if ($LASTEXITCODE) { throw 'Mevki şablonu üretilemedi.' }
$players = @($template | ConvertFrom-Csv)
$keys = @($players[0].PSObject.Properties.Name | Select-Object -Skip 3)
$lines = [System.Collections.Generic.List[string]]::new()
$lines.Add($template[0])

foreach ($player in $players) {
    $properties = [ordered]@{}
    foreach ($key in $keys) {
        $base = [int] $player.$key
        $choices = @([Math]::Max(0, $base-5), $base, [Math]::Min(100, $base+5)) | Sort-Object -Unique
        $properties[$key] = @{ type = 'integer'; enum = @($choices) }
    }
    $choicesText = ($keys | ForEach-Object { "$_ = $($properties[$_].enum -join '/')" }) -join ', '
    $prompt = "Mevki: $($player.role). Kadro sırası: $($player.slot). Bu futbolcu için 10 teknik, 5 karakteristik ve 5 fiziksel puan seç. Mevkiyi ve oyuncunun bireysel farklılığını yansıt. Her alan için yalnızca sunulan değerlerden birini kullan. $choicesText"
    $request = @{
        model = $model; stream = $false; think = $false
        format = @{ type = 'object'; properties = $properties; required = $keys; additionalProperties = $false }
        options = @{ temperature = 0; seed = [long]$Seed; num_ctx = 4096; num_predict = 512 }
        messages = @(@{ role = 'user'; content = $prompt })
    }
    $reply = Invoke-RestMethod -Uri 'http://127.0.0.1:11434/api/chat' -Method Post -ContentType 'application/json; charset=utf-8' -TimeoutSec 180 -Body ($request | ConvertTo-Json -Depth 10 -Compress)
    if (!$reply.done -or $reply.done_reason -eq 'length') { throw "Tamamlanmamış model yanıtı, oyuncu $($player.slot)." }
    $scores = $reply.message.content | ConvertFrom-Json -AsHashtable
    if ($scores.Count -ne $keys.Count) { throw "Özellik sayısı geçersiz, oyuncu $($player.slot)." }
    foreach ($key in $keys) {
        $value = $scores[$key]
        if (($value -isnot [int] -and $value -isnot [long]) -or $value -notin $properties[$key].enum) {
            throw "Geçersiz model önerisi, oyuncu $($player.slot), özellik $key."
        }
    }
    $lines.Add((@($player.slot, $player.role, $player.playerId) + @($keys | ForEach-Object { $scores[$_] })) -join ',')
    Write-Progress -Activity 'Qwen kadroyu hazırlıyor' -Status "$($player.slot + ' / 21')" -PercentComplete (100*$lines.Count/23)
}

$destination = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputPath)
$folder = [IO.Path]::GetDirectoryName($destination)
[IO.Directory]::CreateDirectory($folder) | Out-Null
$staging = Join-Path $folder ([IO.Path]::GetRandomFileName())
try {
    [IO.File]::WriteAllLines($staging, $lines, [Text.UTF8Encoding]::new($false))
    & $tool validate $staging
    if ($LASTEXITCODE) { throw 'Oyun kabuğu kadroyu reddetti.' }
    [IO.File]::Move($staging, $destination, $true)
} finally {
    if ([IO.File]::Exists($staging)) { [IO.File]::Delete($staging) }
    Write-Progress -Activity 'Qwen kadroyu hazırlıyor' -Completed
}
Write-Output "Kadro kaydedildi: $destination"
