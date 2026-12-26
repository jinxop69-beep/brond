<#
Vice Audio: instalar, desinstalar o comprobar.
No descarga nada, no pide permisos de administrador, no toca archivos del juego ni partidas.
  -Accion Instalar | Desinstalar | Comprobar
  -Bin "ruta"      carpeta donde esta vise_core.dll (la carpeta bin de LMB)
  -AjustarVise     pone frame_gen_compat = safe en vise.ini (con copia; se revierte al desinstalar)
  -BorrarMusica    al desinstalar, borra tambien la carpeta de musica
#>
param(
    [ValidateSet('Instalar', 'Desinstalar', 'Comprobar')][string]$Accion = 'Instalar',
    [string]$Bin = '',
    [switch]$AjustarVise,
    [switch]$BorrarMusica,
    [switch]$SinPreguntas
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2

function Fallo([string]$m) { Write-Host "ERROR: $m" -ForegroundColor Red; exit 1 }

function Buscar-Bin {
    if ($Bin) {
        foreach ($c in @($Bin, (Join-Path $Bin 'bin'))) {
            if (Test-Path -LiteralPath (Join-Path $c 'vise_core.dll')) { return (Resolve-Path -LiteralPath $c).ProviderPath }
        }
        Fallo "No encuentro vise_core.dll en '$Bin'. Instala primero VISE en la carpeta bin de LMB."
    }
    # Este script tambien se guarda en bin\plugins\ViceAudio para poder desinstalar sin el paquete.
    $propio = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
    if ($propio -and (Test-Path -LiteralPath (Join-Path $propio 'vise_core.dll'))) { return $propio }
    $raices = @()
    if ($env:LOCALAPPDATA) { $raices += (Join-Path (Join-Path $env:LOCALAPPDATA 'AmericasLauncher') 'sources') }
    $hallados = @()
    foreach ($r in $raices) {
        if (Test-Path -LiteralPath $r) {
            $hallados += @(Get-ChildItem -LiteralPath $r -Filter 'vise_core.dll' -Recurse -Depth 5 -File -ErrorAction SilentlyContinue | ForEach-Object { $_.DirectoryName })
        }
    }
    $hallados = @($hallados | Sort-Object -Unique)
    if ($hallados.Count -eq 1) { return $hallados[0] }
    if ($hallados.Count -gt 1) {
        Write-Host 'Hay varias instalaciones:'
        for ($i = 0; $i -lt $hallados.Count; $i++) { Write-Host "  $($i + 1)) $($hallados[$i])" }
        if ($SinPreguntas) { Fallo 'Indica cual con -Bin.' }
        $n = 0
        if ([int]::TryParse((Read-Host 'Numero'), [ref]$n) -and $n -ge 1 -and $n -le $hallados.Count) { return $hallados[$n - 1] }
        Fallo 'Seleccion no valida.'
    }
    if ($SinPreguntas) { Fallo 'No encuentro VISE. Indica la carpeta con -Bin.' }
    $script:Bin = (Read-Host 'No encuentro VISE. Pega la ruta de la carpeta bin de LMB').Trim().Trim('"')
    if (-not $script:Bin) { Fallo 'Sin ruta.' }
    return (Buscar-Bin)
}

function Comprobar-Cerrado([string]$carpeta) {
    foreach ($p in @(Get-Process -Name 'larp*' -ErrorAction SilentlyContinue)) {
        $ruta = $null
        try { $ruta = $p.Path } catch { }
        if (-not $ruta -or $ruta.StartsWith($carpeta, [StringComparison]::OrdinalIgnoreCase)) { Fallo 'El juego esta abierto. Cierralo y repite.' }
    }
}

function Leer-Clave([string[]]$lineas, [string]$clave) {
    $seccion = ''
    foreach ($l in $lineas) {
        if ($l -match '^\s*\[(.+?)\]') { $seccion = $Matches[1].Trim() }
        elseif ($seccion -eq 'vise' -and $l -match ('^\s*' + [regex]::Escape($clave) + '\s*=\s*([^;#]*)')) { return $Matches[1].Trim() }
    }
    return $null
}

# valor $null = quitar la clave
function Poner-Clave([string[]]$lineas, [string]$clave, $valor) {
    $r = New-Object System.Collections.Generic.List[string]
    $seccion = ''; $hecho = $false; $hay = $false
    foreach ($l in $lineas) {
        if ($l -match '^\s*\[(.+?)\]') { $seccion = $Matches[1].Trim() }
        if ($seccion -eq 'vise' -and $l -match ('^\s*' + [regex]::Escape($clave) + '\s*=')) {
            if ($null -ne $valor -and -not $hecho) { $r.Add("$clave = $valor"); $hecho = $true }
            continue
        }
        $r.Add($l)
        if ($seccion -eq 'vise' -and $l -match '^\s*\[') {
            $hay = $true
            if ($null -ne $valor -and $null -eq (Leer-Clave $lineas $clave)) { $r.Add("$clave = $valor"); $hecho = $true }
        }
    }
    if ($null -ne $valor -and -not $hay) { $r.Add('[vise]'); $r.Add("$clave = $valor") }
    return , $r.ToArray()
}

function Leer-Lineas([string]$f) { return , [IO.File]::ReadAllLines($f) }
function Escribir-Lineas([string]$f, [string[]]$l) { [IO.File]::WriteAllLines($f, $l, (New-Object Text.UTF8Encoding($false))) }
function Huella([string]$f) { return (Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash.ToLowerInvariant() }

$destino = Buscar-Bin
$plugins = Join-Path $destino 'plugins'
$ini = Join-Path $destino 'vise.ini'
if (Test-Path -LiteralPath $ini) {
    $pd = Leer-Clave (Leer-Lineas $ini) 'plugins_dir'
    if ($pd -and $pd -notmatch '\.\.' -and -not [IO.Path]::IsPathRooted($pd)) { $plugins = Join-Path $destino $pd }
}
$asi = Join-Path $plugins 'ViceAudio.asi'
$datos = Join-Path $plugins 'ViceAudio'
$registro = Join-Path $datos 'instalacion.json'

function Informe {
    Write-Host "Carpeta: $destino"
    $exe = @(Get-ChildItem -LiteralPath $destino -Filter 'larp*.exe' -File -ErrorAction SilentlyContinue)
    if ($exe.Count) { Write-Host "[ok] LMB: $(($exe | ForEach-Object { $_.Name }) -join ', ')" } else { Write-Host '[?]  No veo larp.exe aqui; comprueba que es la carpeta bin de LMB' }
    if (Test-Path -LiteralPath (Join-Path $destino 'xinput1_4.dll')) { Write-Host '[ok] Cargador de VISE (xinput1_4.dll)' } else { Write-Host '[!]  Falta xinput1_4.dll: VISE no se cargara' }
    if (Test-Path -LiteralPath $asi) { Write-Host '[ok] ViceAudio.asi instalado' } else { Write-Host '[ ]  ViceAudio.asi no instalado' }
    $xe = Join-Path (Join-Path $destino 'bin') 'xess'
    if (-not (Test-Path -LiteralPath $xe)) { $xe = Join-Path $destino 'xess' }
    foreach ($d in 'libxess_fg.dll', 'libxell.dll') {
        if (Test-Path -LiteralPath (Join-Path $xe $d)) { Write-Host "[ok] XeSS FG: $d" } else { Write-Host "[?]  No veo $d en $xe (necesario para XeSS Frame Generation)" }
    }
    $l = @()
    if (Test-Path -LiteralPath $ini) { $l = Leer-Lineas $ini }
    $fg = Leer-Clave $l 'frame_gen_compat'
    if ($fg -eq 'safe') { Write-Host '[ok] vise.ini: frame_gen_compat = safe' }
    else { Write-Host "[!]  vise.ini: frame_gen_compat = $(if ($fg) { $fg } else { '(sin definir, auto)' }). Para XeSS FG se recomienda safe: repite con -AjustarVise" }
}

if ($Accion -eq 'Comprobar') { Informe; exit 0 }
Comprobar-Cerrado $destino

if ($Accion -eq 'Instalar') {
    $sumas = Join-Path $PSScriptRoot 'SHA256SUMS.txt'
    if (-not (Test-Path -LiteralPath $sumas)) { Fallo 'Falta SHA256SUMS.txt; vuelve a extraer el paquete completo.' }
    foreach ($l in (Leer-Lineas $sumas)) {
        if ($l -match '^([0-9a-f]{64})\s+(.+)$') {
            $esperada = $Matches[1]; $nombre = $Matches[2]
            $f = Join-Path $PSScriptRoot $nombre
            if (-not (Test-Path -LiteralPath $f)) { Fallo "Falta $nombre en el paquete." }
            if ((Huella $f) -ne $esperada) { Fallo "$nombre esta danado o modificado." }
        }
    }
    $previo = $null
    if (Test-Path -LiteralPath $registro) { $previo = [IO.File]::ReadAllText($registro) | ConvertFrom-Json }
    if (-not $AjustarVise -and -not $SinPreguntas) {
        $actual = $null
        if (Test-Path -LiteralPath $ini) { $actual = Leer-Clave (Leer-Lineas $ini) 'frame_gen_compat' }
        if ($actual -ne 'safe') { $AjustarVise = (Read-Host 'Para conservar XeSS Frame Generation conviene frame_gen_compat = safe en vise.ini (se guarda copia y se revierte al desinstalar). Cambiarlo? (S/n)') -notmatch '^[nN]' }
    }
    $cambio = $null
    if ($previo -and $previo.viseIni) { $cambio = $previo.viseIni }
    New-Item -ItemType Directory -Force -Path $plugins, $datos, (Join-Path $datos 'music') | Out-Null
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'ViceAudio.asi') -Destination $asi -Force
    foreach ($f in 'ViceAudio-Setup.ps1', 'Desinstalar.cmd', 'LICENCIAS.txt') { Copy-Item -LiteralPath (Join-Path $PSScriptRoot $f) -Destination (Join-Path $datos $f) -Force }
    if ($AjustarVise) {
        $l = @()
        if (Test-Path -LiteralPath $ini) {
            $l = Leer-Lineas $ini
            $copia = "$ini.vice-audio.bak"
            if (-not (Test-Path -LiteralPath $copia)) { Copy-Item -LiteralPath $ini -Destination $copia }
        }
        $antes = Leer-Clave $l 'frame_gen_compat'
        if ($antes -ne 'safe') {
            if (-not $cambio) { $cambio = [pscustomobject]@{ clave = 'frame_gen_compat'; antes = $antes; puesto = 'safe'; creado = -not (Test-Path -LiteralPath $ini) } }
            Escribir-Lineas $ini (Poner-Clave $l 'frame_gen_compat' 'safe')
        }
    }
    $j = [pscustomobject]@{ producto = 'Vice Audio'; asi = (Huella $asi); viseIni = $cambio } | ConvertTo-Json
    [IO.File]::WriteAllText($registro, $j, (New-Object Text.UTF8Encoding($false)))
    Informe
    Write-Host ''
    Write-Host "Listo. Copia tu musica (MP3, FLAC, WAV, OGG) en: $(Join-Path $datos 'music')" -ForegroundColor Green
    exit 0
}

# Desinstalar
if (Test-Path -LiteralPath $registro) {
    $previo = [IO.File]::ReadAllText($registro) | ConvertFrom-Json
    if ($previo.viseIni -and (Test-Path -LiteralPath $ini)) {
        $l = Leer-Lineas $ini
        if ((Leer-Clave $l $previo.viseIni.clave) -eq $previo.viseIni.puesto) { # solo si nadie lo ha cambiado despues
            $n = Poner-Clave $l $previo.viseIni.clave $previo.viseIni.antes
            if ($previo.viseIni.creado -and (($n | Where-Object { $_.Trim() }) -join '') -eq '[vise]') { Remove-Item -LiteralPath $ini -Force }
            else { Escribir-Lineas $ini $n }
            Write-Host 'vise.ini: valor anterior restaurado'
        }
    }
    if (Test-Path -LiteralPath "$ini.vice-audio.bak") { Remove-Item -LiteralPath "$ini.vice-audio.bak" -Force }
}
if (Test-Path -LiteralPath $asi) { Remove-Item -LiteralPath $asi -Force; Write-Host 'Borrado ViceAudio.asi' }
if (Test-Path -LiteralPath $datos) {
    foreach ($f in 'vice-audio.ini', 'vice-audio.ini.tmp', 'instalacion.json', 'ViceAudio-Setup.ps1', 'Desinstalar.cmd', 'LICENCIAS.txt') {
        $r = Join-Path $datos $f
        if (Test-Path -LiteralPath $r) { Remove-Item -LiteralPath $r -Force }
    }
    $musica = Join-Path $datos 'music'
    if (Test-Path -LiteralPath $musica) {
        $tiene = @(Get-ChildItem -LiteralPath $musica -Force).Count -gt 0
        if ($tiene -and -not $BorrarMusica -and -not $SinPreguntas) { $BorrarMusica = (Read-Host "Borrar tambien tu musica de '$musica'? (s/N)") -match '^[sS]' }
        if (-not $tiene -or $BorrarMusica) { Remove-Item -LiteralPath $musica -Recurse -Force }
        else { Write-Host "Tu musica se conserva en: $musica" }
    }
    if (@(Get-ChildItem -LiteralPath $datos -Force).Count -eq 0) { Remove-Item -LiteralPath $datos -Force }
}
Write-Host 'Vice Audio desinstalado.' -ForegroundColor Green
exit 0
