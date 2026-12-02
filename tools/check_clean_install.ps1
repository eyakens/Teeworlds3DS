param([string]$Directory=$PSScriptRoot)
$ErrorActionPreference='Stop'
$Manifest=Get-Content (Join-Path $Directory 'clean-install-manifest.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$Bad=0;$Checked=0
foreach($Entry in $Manifest.files_sha256.PSObject.Properties){
    $Name=$Entry.Name
    if(!$Name -or $Name.StartsWith('/') -or $Name.Contains('\') -or $Name.Contains(':') -or @($Name.Split('/') | Where-Object {$_ -eq '..'}).Count){throw 'Unsafe manifest path'}
    $Path=Join-Path $Directory $Name
    if(!(Test-Path -LiteralPath $Path -PathType Leaf)){
        Write-Output "MISSING: $Name";$Bad++;continue
    }
    $Hash=(Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
    if($Hash -ne $Entry.Value){Write-Output "DIFFERENT: $Name";$Bad++}
    $Checked++
}
Write-Output "Checked: $Checked; missing/different: $Bad"
if($Bad){exit 1}
Write-Output 'OK: all packaged files match. User files were not modified.'
exit 0
