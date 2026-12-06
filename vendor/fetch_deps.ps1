<# Downloads single-header C dependencies into vendor/ on Windows #>
$ErrorActionPreference = "Stop"
$v = $PSScriptRoot

$downloads = @(
    @{ Dir="sokol";   File="sokol_app.h";     Url="https://raw.githubusercontent.com/floooh/sokol/master/sokol_app.h" },
    @{ Dir="sokol";   File="sokol_gfx.h";     Url="https://raw.githubusercontent.com/floooh/sokol/master/sokol_gfx.h" },
    @{ Dir="sokol";   File="sokol_glue.h";    Url="https://raw.githubusercontent.com/floooh/sokol/master/sokol_glue.h" },
    @{ Dir="sokol";   File="sokol_log.h";     Url="https://raw.githubusercontent.com/floooh/sokol/master/sokol_log.h" },
    @{ Dir="sokol";   File="sokol_time.h";    Url="https://raw.githubusercontent.com/floooh/sokol/master/sokol_time.h" },
    @{ Dir="sokol";   File="sokol_nuklear.h"; Url="https://raw.githubusercontent.com/floooh/sokol/master/util/sokol_nuklear.h" },
    @{ Dir="nuklear"; File="nuklear.h";       Url="https://raw.githubusercontent.com/Immediate-Mode-UI/Nuklear/master/nuklear.h" },
    @{ Dir="cgltf";   File="cgltf.h";         Url="https://raw.githubusercontent.com/jkuhlmann/cgltf/master/cgltf.h" },
    @{ Dir="stb";     File="stb_image.h";     Url="https://raw.githubusercontent.com/nothings/stb/master/stb_image.h" }
)

foreach ($d in $downloads) {
    $dirPath = Join-Path $v $d.Dir
    if (-not (Test-Path $dirPath)) { New-Item -ItemType Directory -Path $dirPath -Force | Out-Null }
    $dest = Join-Path $dirPath $d.File
    Write-Host "Fetching $($d.Dir)/$($d.File)..."
    Invoke-WebRequest -Uri $d.Url -OutFile $dest
}

$cglmDir = Join-Path $v "cglm"
if (-not (Test-Path $cglmDir)) {
    Write-Host "Cloning cglm (header-only usage)..."
    git clone --depth 1 https://github.com/recp/cglm.git $cglmDir
}
Write-Host "[OK] All vendor dependencies ready." -ForegroundColor Green