# pwsh -File tests/installer_tests.ps1 <carpeta del paquete>
param([Parameter(Mandatory)][string]$Paquete)
$ErrorActionPreference = 'Stop'
$script:fallos = 0
function Check($ok, $m) { if ($ok) { "[ok]    $m" } else { "[FALLO] $m"; $script:fallos++ } }
$base = Join-Path ([IO.Path]::GetTempPath()) "vice audio [prueba] ñ"
if (Test-Path -LiteralPath $base) { Remove-Item -LiteralPath $base -Recurse -Force }
$env:LOCALAPPDATA = $base
$bin = Join-Path $base 'AmericasLauncher/sources/larp/bin'
[void][IO.Directory]::CreateDirectory((Join-Path $bin 'plugins'))
foreach ($f in 'vise_core.dll', 'xinput1_4.dll', 'larp.exe', 'plugins/otro.asi') { [IO.File]::WriteAllText((Join-Path $bin $f), $f) }
$ini = Join-Path $bin 'vise.ini'
$texto = "; mi configuracion`n[vise]`ntick_hz = 60`nframe_gen_compat = auto`n`n[luau]`nmax_scripts = 64`n"
[IO.File]::WriteAllText($ini, $texto)
function Foto { Get-ChildItem -LiteralPath $bin -Recurse -File | Sort-Object FullName | ForEach-Object { "$($_.FullName) $((Get-FileHash -LiteralPath $_.FullName).Hash)" } }
$exe = (Get-Process -Id $PID).Path
$setup = Join-Path $Paquete 'ViceAudio-Setup.ps1'
$ps = if ($env:PWSH) { $env:PWSH } else { $exe }
function Correr([string]$s, [string[]]$a) { $script:salida = & $ps -NoProfile -File $s @a 2>&1 | Out-String; $script:rc = $LASTEXITCODE }

$antes = Foto
Correr $setup @('-Accion', 'Instalar', '-SinPreguntas', '-AjustarVise')
Check ($rc -eq 0) "instala (autodeteccion)"; if ($rc) { $salida }
$asi = Join-Path $bin 'plugins/ViceAudio.asi'; $d = Join-Path $bin 'plugins/ViceAudio'
Check (Test-Path -LiteralPath $asi) 'copia el complemento'
$t = [IO.File]::ReadAllText($ini)
Check ($t -match '(?m)^frame_gen_compat = safe\r?$' -and $t -match 'max_scripts = 64' -and $t -match 'mi configuracion' -and $t -notmatch '= auto') 'ajusta solo una clave de vise.ini'
[IO.File]::WriteAllText((Join-Path $d 'vice-audio.ini'), 'mia')
Correr $setup @('-Accion', 'Instalar', '-SinPreguntas', '-AjustarVise')
Check ($rc -eq 0 -and [IO.File]::ReadAllText((Join-Path $d 'vice-audio.ini')) -eq 'mia') 'reinstalar conserva la configuracion'
Correr (Join-Path $d 'ViceAudio-Setup.ps1') @('-Accion', 'Desinstalar', '-SinPreguntas')
Check ($rc -eq 0) 'desinstala desde la copia instalada'; if ($rc) { $salida }
Check ([IO.File]::ReadAllText($ini) -ceq $texto) 'vise.ini vuelve a su contenido, byte a byte'
$despues = Foto
Check (-not (Compare-Object ($antes | Where-Object { $_ -notmatch 'vise.ini' }) ($despues | Where-Object { $_ -notmatch 'vise.ini' }))) 'no queda ningun resto'
Check (-not (Test-Path -LiteralPath $d)) 'carpeta de datos borrada'

Correr $setup @('-Accion', 'Instalar', '-SinPreguntas')
Check ([IO.File]::ReadAllText($ini) -match '= auto') 'sin -AjustarVise no toca vise.ini'
[IO.File]::WriteAllText((Join-Path $d 'music/tema.mp3'), 'x')
Correr $setup @('-Accion', 'Desinstalar', '-SinPreguntas')
Check (Test-Path -LiteralPath (Join-Path $d 'music/tema.mp3')) 'conserva la musica del usuario'
Correr $setup @('-Accion', 'Desinstalar', '-SinPreguntas', '-BorrarMusica')
Check (-not (Test-Path -LiteralPath $d)) 'la borra si se pide'

Remove-Item -LiteralPath $ini
Correr $setup @('-Accion', 'Instalar', '-SinPreguntas', '-AjustarVise', '-Bin', $bin)
Check ($rc -eq 0 -and [IO.File]::ReadAllText($ini) -match '(?s)\[vise\].*safe') 'crea vise.ini si no existe'
Correr $setup @('-Accion', 'Desinstalar', '-SinPreguntas', '-Bin', $bin)
Check (-not (Test-Path -LiteralPath $ini)) 'y lo quita despues'

# vise.ini en ANSI, con cambios posteriores del usuario
$ansi = [Text.Encoding]::GetEncoding(28591)
[IO.File]::WriteAllText($ini, "; configuraci$([char]0xF3)n`r`n[vise]`r`nframe_gen_compat=auto`r`ntick_hz=60", $ansi)
$original = [IO.File]::ReadAllBytes($ini)
Correr $setup @('-Accion', 'Instalar', '-SinPreguntas', '-AjustarVise', '-Bin', $bin)
$t = [IO.File]::ReadAllText($ini, $ansi)
Check ($t.Contains("configuraci$([char]0xF3)n") -and $t.Contains("safe`r`n") -and $t.EndsWith('tick_hz=60')) 'conserva acentos ANSI, saltos de linea y final de vise.ini'
[IO.File]::AppendAllText($ini, "`r`nnueva=1")
Correr $setup @('-Accion', 'Restaurar', '-SinPreguntas', '-Bin', $bin)
$t = [IO.File]::ReadAllText($ini, $ansi)
Check ($rc -eq 0 -and $t.Contains('auto') -and $t.Contains('nueva=1') -and (Test-Path -LiteralPath $asi)) 'restaurar deshace el ajuste, respeta otros cambios y no desinstala'
Correr $setup @('-Accion', 'Desinstalar', '-SinPreguntas', '-Bin', $bin)
[IO.File]::WriteAllBytes($ini, $original)

# Un fallo a mitad de instalacion deja todo igual
$antes = Foto
$env:VICE_AUDIO_PRUEBA_FALLO = '1'
Correr $setup @('-Accion', 'Instalar', '-SinPreguntas', '-AjustarVise', '-Bin', $bin)
$env:VICE_AUDIO_PRUEBA_FALLO = $null
Check ($rc -ne 0 -and -not (Compare-Object $antes (Foto)) -and -not (Test-Path -LiteralPath $d)) 'un fallo a mitad se deshace por completo'

# Actualizar desde 0.1.0: registro sin version, .asi antiguo y ajustes propios
[void][IO.Directory]::CreateDirectory((Join-Path $d 'music'))
[IO.File]::WriteAllText($asi, 'viejo'); [IO.File]::WriteAllText((Join-Path $d 'vice-audio.ini'), 'ajustes')
[IO.File]::Copy($ini, "$ini.vice-audio.bak", $true)
[IO.File]::WriteAllText($ini, [IO.File]::ReadAllText($ini, $ansi).Replace('=auto', ' = safe'), $ansi)
[IO.File]::WriteAllText((Join-Path $d 'instalacion.json'), '{"producto":"Vice Audio","asi":"x","viseIni":{"clave":"frame_gen_compat","antes":"auto","puesto":"safe","creado":false}}')
Correr $setup @('-Accion', 'Instalar', '-SinPreguntas', '-AjustarVise', '-Bin', $bin)
Check ($rc -eq 0 -and $salida -match '0\.2\.0, integro' -and [IO.File]::ReadAllText((Join-Path $d 'vice-audio.ini')) -eq 'ajustes') 'actualiza desde 0.1.0 y conserva los ajustes'; if ($rc) { $salida }
Check ([IO.File]::ReadAllText((Join-Path $d 'respaldo/ViceAudio.asi.anterior')) -eq 'viejo') 'guarda la version anterior'
[IO.File]::WriteAllText((Join-Path $bin 'plugins/spotify_radio.asi'), 'x')
Correr $setup @('-Accion', 'Comprobar', '-Bin', $bin)
Check ($salida -match 'Otro mod de radio: spotify_radio') 'avisa de otro mod de radio'
Remove-Item -LiteralPath (Join-Path $bin 'plugins/spotify_radio.asi')
Correr $setup @('-Accion', 'Desinstalar', '-SinPreguntas', '-Bin', $bin)
Check ($rc -eq 0 -and [IO.File]::ReadAllText($ini, $ansi).Contains('auto') -and -not (Test-Path -LiteralPath $d)) 'desinstala tras actualizar y revierte vise.ini'

$vacio = Join-Path $base 'vacio'; Copy-Item -LiteralPath $Paquete -Destination $vacio -Recurse
[IO.File]::WriteAllText((Join-Path $vacio 'SHA256SUMS.txt'), '')
Correr (Join-Path $vacio 'ViceAudio-Setup.ps1') @('-Accion', 'Instalar', '-SinPreguntas', '-Bin', $bin)
Check ($rc -ne 0 -and -not (Test-Path -LiteralPath $asi)) 'rechaza una lista de sumas vacia'

$mal = Join-Path $base 'paquete'; Copy-Item -LiteralPath $Paquete -Destination $mal -Recurse
[IO.File]::AppendAllText((Join-Path $mal 'ViceAudio.asi'), 'x')
Correr (Join-Path $mal 'ViceAudio-Setup.ps1') @('-Accion', 'Instalar', '-SinPreguntas', '-Bin', $bin)
Check ($rc -ne 0 -and -not (Test-Path -LiteralPath $asi)) 'rechaza un paquete alterado'
Correr $setup @('-Accion', 'Instalar', '-SinPreguntas', '-Bin', $base)
Check ($rc -ne 0) 'rechaza una carpeta sin VISE'
Correr $setup @('-Accion', 'Comprobar', '-Bin', $bin)
Check ($rc -eq 0 -and $salida -match 'frame_gen_compat') 'comprobar informa'
Remove-Item -LiteralPath $base -Recurse -Force
"$fallos fallos"
exit [int]($fallos -gt 0)
