<#
Vice Audio: instalar, desinstalar, restaurar la configuracion o comprobar.
No descarga nada, no pide permisos de administrador, no toca archivos del juego ni partidas.
  -Accion Instalar | Desinstalar | Restaurar | Anterior | Comprobar
                   Restaurar deshace el cambio de vise.ini y devuelve los ajustes de Vice Audio a su valor inicial
                   Anterior vuelve a la version que habia antes de actualizar; repetirlo deshace el cambio
  -Bin "ruta"      carpeta de LMB, o la de vise_core.dll. Sin ella se busca y, si hace falta, se pregunta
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
$Version = '0.6.4'

function Fallo([string]$m) { Write-Host "ERROR: $m" -ForegroundColor Red; exit 1 }

# Desde LMB 0.9 (Moonshot) larp.exe esta en la carpeta principal y no en bin. VISE se carga desde donde este larp.exe.
function Raiz-Lmb([string]$c) {
    if ((Split-Path -Leaf $c) -eq 'bin') {
        $p = Split-Path -Parent $c
        if ($p -and @(Get-ChildItem -LiteralPath $p -File -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^(larp.*|native-vi)\.exe$' }).Count) { return $p }
    }
    return $c
}
function Es-Moonshot([string]$raiz) {
    foreach ($par in @(@('larp.exe', 'larp-manifest.json', 'larp_runtime.dll', 'larp_hal.dll'), @('Native-VI.exe', 'native-vi-manifest.json', 'native_vi_runtime.dll', 'native_vi_hal.dll'))) {
        if (-not (Test-Path -LiteralPath (Join-Path $raiz $par[0]))) { continue }
        foreach ($m in $par[1..3]) { if (Test-Path -LiteralPath (Join-Path $raiz $m)) { return $true } }
    }
    return $false
}

# Carpeta de VISE a partir de una de LMB: la misma, su bin, o la de encima si es bin.
function Con-Vise([string]$c) {
    if (-not $c) { return $null }
    $r = Raiz-Lmb $c
    if (Es-Moonshot $r) { $c = $r } # si hay dos, la que vale es la que esta junto a larp.exe
    foreach ($x in @($c, (Join-Path $c 'bin'))) {
        if (Test-Path -LiteralPath (Join-Path $x 'vise_core.dll')) { return (Resolve-Path -LiteralPath $x).ProviderPath }
    }
    if ((Split-Path -Leaf $c) -eq 'bin') {
        $p = Split-Path -Parent $c
        if ($p -and (Test-Path -LiteralPath (Join-Path $p 'vise_core.dll'))) { return (Resolve-Path -LiteralPath $p).ProviderPath }
    }
    return $null
}
function Es-Lmb([string]$c) {
    foreach ($x in @($c, (Join-Path $c 'bin'))) {
        if (@(Get-ChildItem -LiteralPath $x -Filter 'larp*.exe' -File -ErrorAction SilentlyContinue).Count) { return $true }
    }
    return $false
}

# LMB Launcher se puede descomprimir en cualquier sitio. Pistas, todas de solo lectura: el propio programa si esta
# abierto y las rutas que Windows recuerda de el (preferencia de GPU y Modo Juego).
function Rutas-De-Lmb {
    $rutas = @()
    foreach ($p in @(Get-Process -Name 'larp*' -ErrorAction SilentlyContinue)) { try { $rutas += $p.Path } catch { } }
    $reg = 'HKCU:'
    if ($env:VICE_AUDIO_PRUEBA_REG) { $reg = $env:VICE_AUDIO_PRUEBA_REG }
    try {
        $k = "$reg\Software\Microsoft\DirectX\UserGpuPreferences"
        if (Test-Path -LiteralPath $k) { $rutas += @((Get-Item -LiteralPath $k).GetValueNames()) }
        $k = "$reg\System\GameConfigStore\Children"
        if (Test-Path -LiteralPath $k) {
            foreach ($h in @(Get-ChildItem -LiteralPath $k -ErrorAction SilentlyContinue)) { $rutas += $h.GetValue('MatchedExeFullPath') }
        }
    } catch { }
    $dirs = @()
    foreach ($r in $rutas) {
        if ($r -and $r -match '[\\/]larp[^\\/]*\.exe$') {
            $d = Split-Path -Parent $r
            if ($d -and (Test-Path -LiteralPath $d)) { $dirs += $d }
        }
    }
    return @($dirs | Sort-Object -Unique)
}

# Sitios habituales, sin bajar mucho: no se recorre el disco entero.
function Rutas-Habituales {
    $dirs = @()
    if ($env:LOCALAPPDATA) {
        $am = Join-Path (Join-Path $env:LOCALAPPDATA 'AmericasLauncher') 'sources'
        if (Test-Path -LiteralPath $am) {
            $dirs += @(Get-ChildItem -LiteralPath $am -Filter 'vise_core.dll' -Recurse -Depth 5 -File -ErrorAction SilentlyContinue | ForEach-Object { $_.DirectoryName })
        }
        $dirs += (Join-Path $env:LOCALAPPDATA 'Programs')
    }
    $raices = @()
    if ($env:USERPROFILE) { foreach ($n in 'Desktop', 'Downloads', 'Documents', 'Games', 'Juegos') { $raices += (Join-Path $env:USERPROFILE $n) } }
    foreach ($u in @(Get-PSDrive -PSProvider FileSystem -ErrorAction SilentlyContinue | Where-Object { $_.Root -match '^[A-Za-z]:\\$' })) {
        foreach ($n in 'Games', 'Juegos', 'LMB', 'larp', 'Larp More Better') { $raices += (Join-Path $u.Root $n) }
    }
    foreach ($r in $raices) {
        if (Test-Path -LiteralPath $r) { $dirs += @(Get-ChildItem -LiteralPath $r -Filter 'larp*.exe' -Recurse -Depth 3 -File -ErrorAction SilentlyContinue | ForEach-Object { $_.DirectoryName }) }
    }
    return @($dirs | Sort-Object -Unique)
}

function Pedir-Carpeta {
    try {
        Add-Type -AssemblyName System.Windows.Forms
        $v = New-Object System.Windows.Forms.FolderBrowserDialog
        $v.Description = 'Elige la carpeta de LMB Launcher (donde esta larp-launcher.exe o vise_core.dll)'
        $v.ShowNewFolderButton = $false
        if ($v.ShowDialog() -eq [System.Windows.Forms.DialogResult]::OK) { return $v.SelectedPath }
    } catch { }
    return (Read-Host 'Pega la ruta de la carpeta de LMB (vacio para salir)').Trim().Trim('"')
}

$SinVise = 'Tiene LMB pero no VISE. Abre LMB Launcher e instala VISE desde el, o copia los archivos de VISE junto a larp.exe, y repite.'
function Buscar-Bin {
    if ($Bin) {
        $c = Con-Vise $Bin
        if ($c) { return $c }
        if (Es-Lmb $Bin) { Fallo "'$Bin': $SinVise" }
        Fallo "No encuentro vise_core.dll en '$Bin'. Indica la carpeta de LMB con VISE ya instalado."
    }
    # Este script tambien se guarda en plugins\ViceAudio para poder desinstalar sin el paquete.
    $propio = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
    if ($propio -and (Test-Path -LiteralPath (Join-Path $propio 'vise_core.dll'))) { return $propio }
    $hallados = @(); $sin = @()
    foreach ($donde in 'Rutas-De-Lmb', 'Rutas-Habituales') {
        foreach ($d in @(& $donde)) {
            $c = Con-Vise $d
            if ($c) { $hallados += $c } elseif (Es-Lmb $d) { $sin += $d }
        }
    }
    $hallados = @($hallados | Sort-Object -Unique)
    if ($hallados.Count -eq 1) {
        Write-Host "Encontrado: $($hallados[0])"
        foreach ($d in @($sin | Sort-Object -Unique)) { Write-Host "Sin VISE: $d" }
        if ($SinPreguntas -or $Accion -eq 'Comprobar' -or (Read-Host 'Usar la carpeta encontrada? (S para usarla, N para elegir otra)') -notmatch '^[nN]') { return $hallados[0] }
        $script:Bin = Pedir-Carpeta
        if (-not $script:Bin) { Fallo 'Sin carpeta.' }
        return (Buscar-Bin)
    }
    if ($hallados.Count -gt 1) {
        Write-Host 'Hay varias instalaciones:'
        for ($i = 0; $i -lt $hallados.Count; $i++) { Write-Host "  $($i + 1)) $($hallados[$i])" }
        if ($SinPreguntas) { Fallo 'Indica cual con -Bin.' }
        $n = 0
        if ([int]::TryParse((Read-Host 'Numero (0 para elegir otra carpeta)'), [ref]$n) -and $n -ge 1 -and $n -le $hallados.Count) { return $hallados[$n - 1] }
        if ($n -ne 0) { Fallo 'Seleccion no valida.' }
    } else {
        foreach ($d in @($sin | Sort-Object -Unique)) { Write-Host "$d`: $SinVise" }
        if ($SinPreguntas) { Fallo 'No encuentro VISE. Indica la carpeta con -Bin.' }
        Write-Host 'No encuentro una instalacion con VISE.'
    }
    $script:Bin = Pedir-Carpeta
    if (-not $script:Bin) { Fallo 'Sin carpeta.' }
    return (Buscar-Bin)
}

function Comprobar-Cerrado([string]$carpeta) {
    $carpeta = $carpeta.TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
    foreach ($p in @(Get-Process -Name 'larp*', 'Native-VI' -ErrorAction SilentlyContinue)) {
        $ruta = $null
        try { $ruta = $p.Path } catch { }
        if (-not $ruta -or $ruta.StartsWith($carpeta, [StringComparison]::OrdinalIgnoreCase)) { Fallo 'El juego o LMB Launcher estan abiertos. Cierralos y repite.' }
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
$raiz = Raiz-Lmb $destino
$moonshot = Es-Moonshot $raiz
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
$propios = 'ViceAudio-Setup.ps1', 'Desinstalar.cmd', 'Restaurar.cmd', 'Version-Anterior.cmd', 'Comprobar.cmd', 'LICENCIAS.txt', 'vice-audio-lab.exe'

function Otros-Mods {
    # Nombres exactos y solo donde VISE o LMB los cargan: las copias de seguridad de otros mods no cuentan.
    $carpetas = @($plugins, (Join-Path (Join-Path $destino 'vise') 'plugins'), (Join-Path $destino 'mods'), (Join-Path (Split-Path -Parent $destino) 'mods'), (Join-Path $raiz 'mods'))
    if ($env:LOCALAPPDATA) { $carpetas += (Join-Path (Join-Path $env:LOCALAPPDATA 'larp') 'mods') }
    $r = @()
    foreach ($c in $carpetas) {
        if (-not (Test-Path -LiteralPath $c)) { continue }
        $r += @(Get-ChildItem -LiteralPath $c -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -match '^((spotify_radio|gta6-fm|gta6-custom-radio|viceradio|TheBigRadVIoVise|SpotifyRadioVise)\.asi|(zTheBigRadVIo|zSpotifyRadioTrial)\.dll)$' } | ForEach-Object { $_.FullName })
    }
    return @($r | Sort-Object -Unique)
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

# Con Moonshot, VISE solo sirve si LMB la encuentra. vise.log dice la verdad de lo que paso la ultima vez.
function Informe-Carga {
    $log = Join-Path $destino 'vise.log'
    if ($moonshot -and $destino -ne $raiz) {
        Write-Host "[!]  LMB arranca desde $raiz, pero VISE esta en $destino."
        Write-Host '     LMB 0.9.1 no la carga desde ahi, y sin VISE no hay Vice Music (LMB #1051, sin publicar el 27-12-2026).'
        Write-Host "     Solucion: instala VISE con su Install-VISE.cmd en $raiz, junto a larp.exe, y repite Instalar.cmd."
    } elseif ($moonshot) {
        Write-Host '[ok] LMB Moonshot, con VISE junto a larp.exe'
        if (Test-Path -LiteralPath (Join-Path (Join-Path $raiz 'bin') 'vise_core.dll')) { Write-Host '[ ]  Hay otra VISE en bin que este LMB no usa' }
    }
    if (-not (Test-Path -LiteralPath $log)) { Write-Host '[ ]  VISE aun no ha dejado vise.log: abre el juego una vez y repite Comprobar.cmd'; return }
    $t = ''
    try { # puede estar abierto por el juego, y ser grande: basta el final
        $f = New-Object IO.FileStream($log, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]'ReadWrite, Delete')
        try {
            if ($f.Length -gt 1MB) { [void]$f.Seek(-1MB, [IO.SeekOrigin]::End) }
            $t = (New-Object IO.StreamReader($f)).ReadToEnd()
        } finally { $f.Dispose() }
    } catch { Write-Host '[?]  No se puede leer vise.log'; return }
    $cuando = (Get-Item -LiteralPath $log).LastWriteTime.ToString('dd-MM-yyyy HH:mm')
    if ($t.Contains('[Vice Audio] Listo')) { Write-Host "[ok] vise.log ($cuando): VISE cargo Vice Audio" }
    elseif ($t.Contains('[Vice Audio]')) { Write-Host "[!]  vise.log ($cuando): Vice Audio se cargo pero no llego a activarse; busca [Vice Audio] en ese archivo" }
    else { Write-Host "[?]  vise.log ($cuando) no menciona Vice Audio: no has abierto el juego desde que la instalaste, o VISE no la cargo" }
    if ($t -match 'Emisora propia: puesto \d+ de \d+, \d+ visibles, nombre si, orden hecho') { Write-Host '[ok] Emisora Vice Music puesta en la rueda, con todas las originales' }
    elseif ($t.Contains('la emisora propia ocupa el sitio de una original')) { Write-Host '[!]  Emisora Vice Music puesta en el sitio de una original hasta reiniciar el juego' }
    elseif ($t.Contains('[Vice Audio] Rueda:')) { Write-Host '[!]  La emisora Vice Music no consta en la rueda; envia ViceAudio\rueda.txt' }
    if ($t -match 'game ui phone: unavailable') { Write-Host '[!]  Esta VISE no puede usar el movil con este LMB, asi que no hay icono. Con LMB 0.9.1 actualiza a VISE 1.1.0 o posterior; mientras, Vice Music se abre con F6' }
    elseif ($t.Contains('[Vice Audio] Icono visible en el movil')) { Write-Host '[ok] Icono de Vice Music visto en el movil' }
    elseif ($t.Contains('[Vice Audio] El icono no aparece') -or $t.Contains('[Vice Audio] El movil no acepto')) { Write-Host '[!]  VISE no ha puesto el icono de Vice Music en el movil; busca "game ui phone" en vise.log' }
    elseif ($t.Contains('[Vice Audio] Icono de Vice Music pedido')) { Write-Host '[ ]  Icono de Vice Music pedido: abre el movil dentro del juego para que aparezca' }
}

function Informe {
    Write-Host "Carpeta: $destino"
    $exe = @(Get-ChildItem -LiteralPath $(if ($moonshot) { $raiz } else { $destino }) -Filter 'larp*.exe' -File -ErrorAction SilentlyContinue)
    if ($exe.Count) { Write-Host "[ok] LMB: $(($exe | ForEach-Object { $_.Name }) -join ', ')" } else { Write-Host '[?]  No veo larp.exe aqui; comprueba que es la carpeta de LMB' }
    if (Test-Path -LiteralPath (Join-Path $destino 'xinput1_4.dll')) { Write-Host '[ok] Cargador de VISE (xinput1_4.dll)' } else { Write-Host '[!]  Falta xinput1_4.dll: VISE no se cargara' }
    if (Test-Path -LiteralPath $asi) {
        $reg = Leer-Registro
        $ver = Campo $reg 'version'; if (-not $ver) { $ver = 'anterior a 0.2.0' }
        if (-not $reg) { Write-Host '[?]  ViceAudio.asi instalado a mano, sin registro' }
        elseif ((Campo $reg 'asi') -eq (Huella $asi)) { Write-Host "[ok] ViceAudio.asi $ver, integro" }
        else { Write-Host '[!]  ViceAudio.asi no coincide con el que se instalo: vuelve a instalar' }
    } else { Write-Host '[ ]  ViceAudio.asi no instalado' }
    foreach ($o in (Otros-Mods)) { Write-Host "[!]  Otro mod de radio: $(Split-Path -Leaf $o), en $(Split-Path -Parent $o). Usa solo uno a la vez: Vice Audio queda bloqueada mientras este cargado" }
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
    if ((Leer-Clave $l 'enable_overlay') -match '^(1|true|yes|on)$') { Write-Host '[!]  vise.ini: enable_overlay activado. El overlay de VISE puede desactivar Frame Generation; Vice Audio no lo necesita' }
    Informe-Carga
}

# Si el juego se cerro de golpe con Spotify bajado, el volumen que tenia esta apuntado. Devuelve $true si no queda nada pendiente.
$apunte = Join-Path $datos 'spotify-volumen.txt'
function Volumen-Apuntado {
    try { foreach ($l in (Leer-Lineas $apunte)) { if ($l -match '^\S+ (0(?:\.\d+)?|1) ') { return "$([Math]::Round([double]::Parse($Matches[1], [Globalization.CultureInfo]::InvariantCulture) * 100)) %" } } } catch { }
    return ''
}
function Devolver-Volumen {
    if (-not (Test-Path -LiteralPath $apunte)) { return $true }
    $lab = Join-Path $PSScriptRoot 'vice-audio-lab.exe'
    $rc = 4
    if (Test-Path -LiteralPath $lab) { try { & $lab '--restaurar-volumen' $datos | Out-Null; $rc = $LASTEXITCODE } catch { $rc = 4 } }
    if ($rc -eq 0) { Write-Host '[ok] Volumen de Spotify en Windows: devuelto'; return $true }
    Write-Host '[!]  Spotify quedo con el volumen cambiado en Windows. Abre Spotify, pon algo a sonar y repite Restaurar.cmd,'
    Write-Host '     o subelo a mano: Configuracion, Sistema, Sonido, Mezclador de volumen.'
    $v = Volumen-Apuntado
    if ($v) { Write-Host "     Lo tenias al $v." }
    return $false
}

if ($Accion -eq 'Comprobar') {
    Informe
    if (Test-Path -LiteralPath $apunte) { Write-Host '[?]  Volumen de Spotify: hay uno pendiente de devolver (normal con el juego abierto). Con el juego cerrado, usa Restaurar.cmd' }
    exit 0
}
Comprobar-Cerrado $raiz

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
    # Vice Audio se quedo en bin al pasar a Moonshot: se copia lo tuyo a donde ahora se lee. Lo de bin no se borra.
    $origen = $null
    if ($moonshot -and $destino -eq $raiz -and -not $habiaDatos) {
        $o = Join-Path (Join-Path (Join-Path $raiz 'bin') 'plugins') 'ViceAudio'
        if (Test-Path -LiteralPath $o) { $origen = $o }
    }
    $guardado = @{}
    foreach ($f in @($asi, $ini, $registro, $asiAnterior) + @($propios | ForEach-Object { Join-Path $datos $_ })) {
        if (Test-Path -LiteralPath $f) { $guardado[$f] = [IO.File]::ReadAllBytes($f) } else { $guardado[$f] = $null }
    }
    $habiaCopia = Test-Path -LiteralPath $copiaIni
    try {
        New-Item -ItemType Directory -Force -Path $plugins, $datos, (Join-Path $datos 'music') | Out-Null
        $anterior = Campo $previo 'anterior'
        if ($origen) {
            foreach ($f in 'vice-audio.ini', 'sesion.txt', 'historial.txt', 'spotify-accesos.txt', 'spotify-volumen.txt') {
                $v = Join-Path $origen $f
                if (Test-Path -LiteralPath $v) { Copy-Item -LiteralPath $v -Destination (Join-Path $datos $f) -Force }
            }
            $m = Join-Path $origen 'music'
            if (Test-Path -LiteralPath $m) { foreach ($x in @(Get-ChildItem -LiteralPath $m -Force)) { Copy-Item -LiteralPath $x.FullName -Destination (Join-Path $datos 'music') -Recurse -Force } }
            $viejo = Join-Path (Split-Path -Parent $origen) 'ViceAudio.asi'
            if (-not (Test-Path -LiteralPath $asi) -and (Test-Path -LiteralPath $viejo) -and (Huella $viejo) -ne $vistos['ViceAudio.asi']) { # para poder volver a ella
                New-Item -ItemType Directory -Force -Path $respaldo | Out-Null
                Copy-Item -LiteralPath $viejo -Destination $asiAnterior -Force
                $verVieja = $null
                try { $verVieja = Campo ([IO.File]::ReadAllText((Join-Path $origen 'instalacion.json')) | ConvertFrom-Json) 'version' } catch { }
                if (-not $verVieja) { $verVieja = 'anterior a 0.2.0' }
                $anterior = [pscustomobject]@{ version = $verVieja; asi = (Huella $asiAnterior) }
            }
        }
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
    if ($origen) { Write-Host "[ok] Tus ajustes, musica y listas se han copiado desde $origen. Esa carpeta ya no se usa: quitala con su Desinstalar.cmd cuando quieras" }
    Write-Host ''
    Write-Host "Listo: Vice Audio $Version. Copia tu musica (MP3, FLAC, WAV, OGG) en: $(Join-Path $datos 'music')" -ForegroundColor Green
    exit 0
}

if ($Accion -eq 'Restaurar') {
    $previo = Leer-Registro
    if (-not $previo) { Fallo 'Vice Audio no esta instalado aqui.' }
    [void](Devolver-Volumen)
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
    [void](Devolver-Volumen) # la otra version puede no saber hacerlo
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
if (-not (Devolver-Volumen) -and -not $SinPreguntas) {
    [void](Read-Host 'Pulsa Intro cuando Spotify este abierto y sonando, o sigue sin el')
    [void](Devolver-Volumen)
}
Revertir-Vise (Leer-Registro)
if (Test-Path -LiteralPath $asi) { Remove-Item -LiteralPath $asi -Force; Write-Host 'Borrado ViceAudio.asi' }
if (Test-Path -LiteralPath $datos) {
    foreach ($f in @('vice-audio.ini', 'vice-audio.ini.tmp', 'sesion.txt', 'sesion.txt.tmp', 'historial.txt', 'historial.txt.tmp', 'spotify-accesos.txt', 'spotify-accesos.txt.tmp', 'spotify-volumen.txt', 'spotify-volumen.txt.tmp', 'arranque.tmp', 'rueda.txt', 'instalacion.json', 'instalacion.json.va-tmp', 'respaldo\ViceAudio.asi.anterior', 'respaldo\vice-audio.ini.anterior') + $propios) {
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
