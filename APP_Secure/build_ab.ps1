[CmdletBinding()]
param([switch]$Rebuild)
$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$Dbg = Join-Path $Root "Debug_FLASH"
$OutDir = Join-Path $Root "out"
$LdA = Join-Path $Root "Project_Settings\Linker_Files\S32K144_64_flash.ld"
$LdB = Join-Path $Root "Project_Settings\Linker_Files\S32K144_64_flash_slotB.ld"
$ArgsFile = Join-Path $Dbg "APP_Secure.args"

$ToolchainCandidates = @(
    "E:\S32DS\S32DS\build_tools\gcc_v11.4\gcc-11.4-arm32-eabi\bin",
    "E:\S32DS\S32DS\build_tools\gcc_b1620\gcc-6.3-arm32-eabi\bin"
)

$ToolchainBin = $null
foreach ($c in $ToolchainCandidates) {
    if (Test-Path (Join-Path $c "arm-none-eabi-gcc.exe")) {
        $ToolchainBin = $c
        break
    }
}
if (-not $ToolchainBin) {
    throw "arm-none-eabi-gcc not found. Check S32DS toolchain path."
}

$env:Path = ($ToolchainBin + ";" + $env:Path)
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

function Get-AppObjects {
    if (-not (Test-Path $ArgsFile)) {
        throw ("Missing {0}. Build APP_Secure once in S32DS first." -f $ArgsFile)
    }
    $objs = @()
    foreach ($line in Get-Content $ArgsFile) {
        $t = $line.Trim().Trim('"')
        if ($t -like "./*.o") { $objs += $t }
    }
    if ($objs.Count -eq 0) { throw "No .o entries in APP_Secure.args" }
    foreach ($o in $objs) {
        $rel = $o.Substring(2).Replace("/", "\")
        $p = Join-Path $Dbg $rel
        if (-not (Test-Path $p)) {
            throw ("Missing object: {0}`nBuild APP_Secure in S32DS first." -f $p)
        }
    }
    return $objs
}

function Invoke-AppLink {
    param([string[]]$Objects,[string]$LinkerScript,[string]$ElfPath,[string]$MapPath)
    Push-Location $Dbg
    try {
        $gccArgs = @(
            "-o", $ElfPath, "-T", $LinkerScript, ("-Wl,-Map={0}" -f $MapPath),
            "-Xlinker", "--gc-sections", "-n",
            "-mcpu=cortex-m4", "-mthumb", "-mfloat-abi=hard", "-mfpu=fpv4-sp-d16",
            "-specs=nano.specs", "-specs=nosys.specs"
        ) + $Objects
        & arm-none-eabi-gcc @gccArgs
        if ($LASTEXITCODE -ne 0) { throw ("Link failed: {0}" -f $ElfPath) }
    } finally { Pop-Location }
}

Write-Host ("Toolchain: {0}" -f $ToolchainBin)
$objects = Get-AppObjects
Write-Host ("Objects  : {0}" -f $objects.Count)

$appAElf = Join-Path $OutDir "AppA.elf"
$appAMap = Join-Path $OutDir "AppA.map"
$appABin = Join-Path $OutDir "AppA.bin"
$appBElf = Join-Path $OutDir "AppB.elf"
$appBMap = Join-Path $OutDir "AppB.map"
$appBBin = Join-Path $OutDir "AppB.bin"

Write-Host "==> Link Slot A (0x00010000)"
Invoke-AppLink -Objects $objects -LinkerScript $LdA -ElfPath $appAElf -MapPath $appAMap
& arm-none-eabi-objcopy -O binary $appAElf $appABin
& arm-none-eabi-size $appAElf

Write-Host "==> Link Slot B (0x00048000)"
Invoke-AppLink -Objects $objects -LinkerScript $LdB -ElfPath $appBElf -MapPath $appBMap
& arm-none-eabi-objcopy -O binary $appBElf $appBBin
& arm-none-eabi-size $appBElf

Write-Host ""
Write-Host "Done:"
Write-Host ("  {0}" -f $appABin)
Write-Host ("  {0}" -f $appBBin)
Get-Item $appABin, $appBBin | Format-Table Name, Length, LastWriteTime -AutoSize
