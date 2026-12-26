<#
Vice Audio: instalar, desinstalar, restaurar la configuracion o comprobar.
No descarga nada, no pide permisos de administrador, no toca archivos del juego ni partidas.
  -Accion Instalar | Desinstalar | Restaurar | Anterior | Comprobar
                   Restaurar deshace el cambio de vise.ini y devuelve los ajustes de Vice Audio a su valor inicial
                   Anterior vuelve a la version que habia antes de actualizar; repetirlo deshace el cambio
  -Bin "ruta"      carpeta donde esta vise_core.dll (la carpeta bin de LMB)
  -AjustarVise     pone frame_gen_compat = safe en vise.ini (con copia; se revierte al desinstalar)
  -BorrarMusica    al desinstalar, borra tambien la carpeta de musica
#>
param(
    [ValidateSet('Instalar', 'Desinstalar', 'Restaurar', 'Anterior', 'Comprobar')][string]$Accion = 'Instalar',
    [string]$Bin = '',
    [switch]$AjustarVise,
    [switch]$BorrarMusica,
    [switch]$SinPreguntas
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2
$Version = '0.2.1'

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

# Latin-1 conserva cada byte tal cual: vise.ini puede estar en UTF-8 o en ANSI.
$Bytes = [Text.Encoding]::GetEncoding(28591)
function Leer-Lineas([string]$f) { return , @([IO.File]::ReadAllText($f, $Bytes) -split "`r?`n") }
# Escribe en un temporal y sustituye: un corte de luz no deja el archivo a medias.
function Escribir-Texto([string]$f, [string]$t, $enc) {
    $tmp = "$f.va-tmp"
    [IO.File]::WriteAllText($tmp, $t, $enc)
    Move-Item -LiteralPath $tmp -Destination $f -Force
}
function Escribir-Lineas([string]$f, [string[]]$l) {
    $fin = "`r`n"
    if ((Test-Path -LiteralPath $f) -and -not [IO.File]::ReadAllText($f, $Bytes).Contains("`r`n")) { $fin = "`n" }
    Escribir-Texto $f ($l -join $fin) $Bytes
}
function Campo($o, [string]$n) { if ($o -and $o.PSObject.Properties[$n]) { return $o.$n } return $null }
function Leer-Registro {
    if (-not (Test-Path -LiteralPath $registro)) { return $null }
    try { return [IO.File]::ReadAllText($registro) | ConvertFrom-Json } catch { Write-Host '[!]  instalacion.json esta danado; se ignora'; return $null }
}
function Guardar-Registro([string]$ver, [string]$huellaAsi, $vise, $anterior) {
    $j = [pscustomobject]@{ producto = 'Vice Audio'; version = $ver; asi = $huellaAsi; viseIni = $vise; anterior = $anterior } | ConvertTo-Json
    Escribir-Texto $registro $j (New-Object Text.UTF8Encoding($false))
}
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
$respaldo = Join-Path $datos 'respaldo'
$asiAnterior = Join-Path $respaldo 'ViceAudio.asi.anterior'
$copiaIni = "$ini.vice-audio.bak"
$propios = 'ViceAudio-Setup.ps1', 'Desinstalar.cmd', 'Restaurar.cmd', 'Version-Anterior.cmd', 'Comprobar.cmd', 'LICENCIAS.txt'

function Otros-Mods {
    if (-not (Test-Path -LiteralPath $plugins)) { return @() }
    # Nombres exactos y solo donde VISE los carga: las copias de seguridad de otros mods no cuentan.
    return @(Get-ChildItem -LiteralPath $plugins -File -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '^(spotify_radio|gta6-fm|gta6-custom-radio|viceradio)\.asi$' } | ForEach-Object { $_.Name } | Sort-Object -Unique)
}

# Deshace el cambio en vise.ini. Si nadie mas lo ha tocado, vuelve byte a byte a la copia.
function Revertir-Vise($previo) {
    $v = Campo $previo 'viseIni'
    if ($v -and (Test-Path -LiteralPath $ini)) {
        $huella = Campo $v 'huella'
        if ($huella -and (Huella $ini) -eq $huella -and ($v.creado -or (Test-Path -LiteralPath $copiaIni))) {
            if ($v.creado) { Remove-Item -LiteralPath $ini -Force } else { Copy-Item -LiteralPath $copiaIni -Destination $ini -Force }
            Write-Host 'vise.ini: restaurado exactamente como estaba'
        } else {
            $l = Leer-Lineas $ini
            if ((Leer-Clave $l $v.clave) -eq $v.puesto) { # solo si nadie ha cambiado despues esa clave
                $n = Poner-Clave $l $v.clave $v.antes
                if ($v.creado -and (($n | Where-Object { $_.Trim() }) -join '') -eq '[vise]') { Remove-Item -LiteralPath $ini -Force }
                else { Escribir-Lineas $ini $n }
                Write-Host 'vise.ini: valor anterior restaurado; se conservan tus otros cambios'
            } else { Write-Host 'vise.ini: esa clave la ha cambiado otro programa; no se toca' }
        }
    }
    if (Test-Path -LiteralPath $copiaIni) { Remove-Item -LiteralPath $copiaIni -Force }
}

function Informe {
    Write-Host "Carpeta: $destino"
    $exe = @(Get-ChildItem -LiteralPath $destino -Filter 'larp*.exe' -File -ErrorAction SilentlyContinue)
    if ($exe.Count) { Write-Host "[ok] LMB: $(($exe | ForEach-Object { $_.Name }) -join ', ')" } else { Write-Host '[?]  No veo larp.exe aqui; comprueba que es la carpeta bin de LMB' }
    if (Test-Path -LiteralPath (Join-Path $destino 'xinput1_4.dll')) { Write-Host '[ok] Cargador de VISE (xinput1_4.dll)' } else { Write-Host '[!]  Falta xinput1_4.dll: VISE no se cargara' }
    if (Test-Path -LiteralPath $asi) {
        $reg = Leer-Registro
        $ver = Campo $reg 'version'; if (-not $ver) { $ver = 'anterior a 0.2.0' }
        if (-not $reg) { Write-Host '[?]  ViceAudio.asi instalado a mano, sin registro' }
        elseif ((Campo $reg 'asi') -eq (Huella $asi)) { Write-Host "[ok] ViceAudio.asi $ver, integro" }
        else { Write-Host '[!]  ViceAudio.asi no coincide con el que se instalo: vuelve a instalar' }
    } else { Write-Host '[ ]  ViceAudio.asi no instalado' }
    foreach ($o in (Otros-Mods)) { Write-Host "[!]  Otro mod de radio: $o. Usa solo uno a la vez" }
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
    $vistos = @{}
    foreach ($l in (Leer-Lineas $sumas)) {
        if ($l -match '^([0-9a-f]{64})\s+(.+?)\s*$') {
            $esperada = $Matches[1]; $nombre = $Matches[2]
            $f = Join-Path $PSScriptRoot $nombre
            if (-not (Test-Path -LiteralPath $f)) { Fallo "Falta $nombre en el paquete." }
            if ((Huella $f) -ne $esperada) { Fallo "$nombre esta danado o modificado." }
            $vistos[$nombre] = $esperada
        }
    }
    foreach ($f in @('ViceAudio.asi') + $propios) { if (-not $vistos.ContainsKey($f)) { Fallo "SHA256SUMS.txt no incluye $f; el paquete no es fiable." } }

    $previo = Leer-Registro
    if (-not $AjustarVise -and -not $SinPreguntas) {
        $actual = $null
        if (Test-Path -LiteralPath $ini) { $actual = Leer-Clave (Leer-Lineas $ini) 'frame_gen_compat' }
        if ($actual -ne 'safe') { $AjustarVise = (Read-Host 'Para conservar XeSS Frame Generation conviene frame_gen_compat = safe en vise.ini (se guarda copia y se revierte al desinstalar). Cambiarlo? (S/n)') -notmatch '^[nN]' }
    }
    $cambio = Campo $previo 'viseIni'

    # Todo lo que se va a sustituir se guarda antes. Si algo falla, se deshace.
    $habiaDatos = Test-Path -LiteralPath $datos
    $habiaRespaldo = Test-Path -LiteralPath $respaldo
    $habiaPlugins = Test-Path -LiteralPath $plugins
    $guardado = @{}
    foreach ($f in @($asi, $ini, $registro, $asiAnterior) + @($propios | ForEach-Object { Join-Path $datos $_ })) {
        if (Test-Path -LiteralPath $f) { $guardado[$f] = [IO.File]::ReadAllBytes($f) } else { $guardado[$f] = $null }
    }
    $habiaCopia = Test-Path -LiteralPath $copiaIni
    try {
        New-Item -ItemType Directory -Force -Path $plugins, $datos, (Join-Path $datos 'music') | Out-Null
        $anterior = Campo $previo 'anterior'
        if ((Test-Path -LiteralPath $asi) -and (Huella $asi) -ne $vistos['ViceAudio.asi']) { # reinstalar lo mismo no pisa la copia
            New-Item -ItemType Directory -Force -Path $respaldo | Out-Null
            Copy-Item -LiteralPath $asi -Destination $asiAnterior -Force
            $verAnterior = Campo $previo 'version'; if (-not $verAnterior) { $verAnterior = 'anterior a 0.2.0' }
            $anterior = [pscustomobject]@{ version = $verAnterior; asi = (Huella $asiAnterior) }
            $conf = Join-Path $datos 'vice-audio.ini'
            if (Test-Path -LiteralPath $conf) { Copy-Item -LiteralPath $conf -Destination (Join-Path $respaldo 'vice-audio.ini.anterior') -Force }
        }
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'ViceAudio.asi') -Destination $asi -Force
        foreach ($f in $propios) {
            $o = Join-Path $PSScriptRoot $f; $d = Join-Path $datos $f
            if ($o -ne $d) { Copy-Item -LiteralPath $o -Destination $d -Force }
        }
        if ((Huella $asi) -ne $vistos['ViceAudio.asi']) { throw 'La copia de ViceAudio.asi no coincide con el original.' }
        if ($AjustarVise) {
            $existe = Test-Path -LiteralPath $ini
            $l = @()
            if ($existe) { $l = Leer-Lineas $ini }
            $antes = Leer-Clave $l 'frame_gen_compat'
            if ($antes -ne 'safe') {
                if ($existe -and -not $cambio) { Copy-Item -LiteralPath $ini -Destination $copiaIni -Force }
                Escribir-Lineas $ini (Poner-Clave $l 'frame_gen_compat' 'safe')
                if ($cambio) { $cambio = [pscustomobject]@{ clave = $cambio.clave; antes = $cambio.antes; puesto = 'safe'; creado = $cambio.creado; huella = '' } }
                else { $cambio = [pscustomobject]@{ clave = 'frame_gen_compat'; antes = $antes; puesto = 'safe'; creado = -not $existe; huella = (Huella $ini) } }
            }
        }
        Guardar-Registro $Version (Huella $asi) $cambio $anterior
        if ($env:VICE_AUDIO_PRUEBA_FALLO) { throw 'Fallo provocado por las pruebas.' }
    } catch {
        $motivo = $_.Exception.Message
        foreach ($f in $guardado.Keys) {
            try {
                if ($null -ne $guardado[$f]) { [IO.File]::WriteAllBytes($f, $guardado[$f]) }
                elseif (Test-Path -LiteralPath $f) { Remove-Item -LiteralPath $f -Force }
            } catch { Write-Host "No se pudo devolver $f a su estado: $($_.Exception.Message)" }
        }
        if (-not $habiaCopia -and (Test-Path -LiteralPath $copiaIni)) { Remove-Item -LiteralPath $copiaIni -Force }
        if (-not $habiaRespaldo -and (Test-Path -LiteralPath $respaldo)) { Remove-Item -LiteralPath $respaldo -Recurse -Force }
        if (-not $habiaDatos -and (Test-Path -LiteralPath $datos)) { Remove-Item -LiteralPath $datos -Recurse -Force } # recien creada: solo contiene lo nuestro
        if (-not $habiaPlugins -and (Test-Path -LiteralPath $plugins) -and @(Get-ChildItem -LiteralPath $plugins -Force).Count -eq 0) { Remove-Item -LiteralPath $plugins -Force }
        Fallo "$motivo Se ha dejado todo como estaba."
    }
    Informe
    Write-Host ''
    Write-Host "Listo: Vice Audio $Version. Copia tu musica (MP3, FLAC, WAV, OGG) en: $(Join-Path $datos 'music')" -ForegroundColor Green
    exit 0
}

if ($Accion -eq 'Restaurar') {
    $previo = Leer-Registro
    if (-not $previo) { Fallo 'Vice Audio no esta instalado aqui.' }
    Revertir-Vise $previo
    Guardar-Registro (Campo $previo 'version') (Campo $previo 'asi') $null (Campo $previo 'anterior')
    $conf = Join-Path $datos 'vice-audio.ini'
    if (Test-Path -LiteralPath $conf) {
        New-Item -ItemType Directory -Force -Path $respaldo | Out-Null
        Move-Item -LiteralPath $conf -Destination (Join-Path $respaldo 'vice-audio.ini.anterior') -Force
        Write-Host 'Ajustes de Vice Audio: valores iniciales la proxima vez (copia en la carpeta respaldo)'
    }
    Write-Host 'Configuracion restaurada. El mod sigue instalado.' -ForegroundColor Green
    exit 0
}

if ($Accion -eq 'Anterior') {
    $previo = Leer-Registro
    if (-not $previo -or -not (Test-Path -LiteralPath $asi)) { Fallo 'Vice Audio no esta instalado aqui.' }
    if (-not (Test-Path -LiteralPath $asiAnterior)) { Fallo 'No hay ninguna version anterior guardada.' }
    $a = Campo $previo 'anterior'
    $verA = Campo $a 'version'; if (-not $verA) { $verA = 'anterior' }
    if ((Campo $a 'asi') -and (Campo $a 'asi') -ne (Huella $asiAnterior)) { Fallo 'La copia de la version anterior esta danada o modificada. No se ha cambiado nada.' }
    $nuevo = [IO.File]::ReadAllBytes($asi); $viejo = [IO.File]::ReadAllBytes($asiAnterior)
    $regViejo = [IO.File]::ReadAllBytes($registro)
    $actual = [pscustomobject]@{ version = (Campo $previo 'version'); asi = (Huella $asi) }
    try {
        [IO.File]::WriteAllBytes($asi, $viejo)
        [IO.File]::WriteAllBytes($asiAnterior, $nuevo)
        Guardar-Registro $verA (Huella $asi) (Campo $previo 'viseIni') $actual
        if ($env:VICE_AUDIO_PRUEBA_FALLO) { throw 'Fallo provocado por las pruebas.' }
    } catch {
        $motivo = $_.Exception.Message
        [IO.File]::WriteAllBytes($asi, $nuevo); [IO.File]::WriteAllBytes($asiAnterior, $viejo); [IO.File]::WriteAllBytes($registro, $regViejo)
        Fallo "$motivo Se ha dejado todo como estaba."
    }
    Write-Host "Ahora esta instalada la version $verA. Tus ajustes, musica y listas no se han tocado. Repite para volver a la $($actual.version)." -ForegroundColor Green
    exit 0
}

# Desinstalar
Revertir-Vise (Leer-Registro)
if (Test-Path -LiteralPath $asi) { Remove-Item -LiteralPath $asi -Force; Write-Host 'Borrado ViceAudio.asi' }
if (Test-Path -LiteralPath $datos) {
    foreach ($f in @('vice-audio.ini', 'vice-audio.ini.tmp', 'arranque.tmp', 'instalacion.json', 'instalacion.json.va-tmp', 'respaldo\ViceAudio.asi.anterior', 'respaldo\vice-audio.ini.anterior') + $propios) {
        $r = Join-Path $datos $f
        if (Test-Path -LiteralPath $r) { Remove-Item -LiteralPath $r -Force }
    }
    if ((Test-Path -LiteralPath $respaldo) -and @(Get-ChildItem -LiteralPath $respaldo -Force).Count -eq 0) { Remove-Item -LiteralPath $respaldo -Force }
    $musica = Join-Path $datos 'music'
    if (Test-Path -LiteralPath $musica) {
        $tiene = @(Get-ChildItem -LiteralPath $musica -Force).Count -gt 0
        if ($tiene -and -not $BorrarMusica -and -not $SinPreguntas) { $BorrarMusica = (Read-Host "Borrar tambien tu musica y tus listas de '$musica'? (s/N)") -match '^[sS]' }
        if (-not $tiene -or $BorrarMusica) { Remove-Item -LiteralPath $musica -Recurse -Force }
        else { Write-Host "Tu musica se conserva en: $musica" }
    }
    if (@(Get-ChildItem -LiteralPath $datos -Force).Count -eq 0) { Remove-Item -LiteralPath $datos -Force }
}
Write-Host 'Vice Audio desinstalado.' -ForegroundColor Green
exit 0
