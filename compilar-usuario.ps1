# Aplicación CPL3. NXE2 por omisión, NXE3 con código multipágina y pila protegida.
param([string]$Fuente='lenguaje/ejemplos/usuario.nxf',[string]$Salida='', [string]$DirectorioTrabajo='', [switch]$Nxe3, [switch]$PilaDinamica)
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
$dir='build/x86/usuario-nxf'
if ($Salida) {
    $carpeta=Split-Path $Salida -Parent
    if (!$carpeta) { $carpeta='.' }
    $dir=Join-Path $carpeta (([IO.Path]::GetFileNameWithoutExtension($Salida))+'-usuario-intermedios')
}
if ($DirectorioTrabajo) { $dir=$DirectorioTrabajo }
New-Item -ItemType Directory -Force $dir | Out-Null
$zig=Join-Path $PSScriptRoot 'tools/zig/zig.exe'
$python=Join-Path $PSScriptRoot 'tools/python/python.exe'
& $python lenguaje/compilador.py $Fuente -o "$dir/programa.c"
if ($LASTEXITCODE -ne 0) { throw 'Fuente de usuario invalida.' }
function Z { & $zig @args; if ($LASTEXITCODE -ne 0) { throw 'Error compilando aplicacion usuario.' } }
$flags=@('-target','x86-freestanding-none','-ffreestanding','-fno-stack-protector','-fno-pic','-fno-builtin','-ffunction-sections','-fdata-sections','-mno-sse','-mno-sse2','-mno-mmx','-Os','-Wall','-Wextra','-Werror','-Ilib')
$enlace = @()
$paquete = @()
# Sondear página a página antes de usar marcos grandes. En el destino
# freestanding se pasa la opción directamente al compilador de Zig.
$flags += @('-Xclang','-fstack-clash-protection')
if ($PilaDinamica) {
    $flags += '-DNXK_PILA_DINAMICA'
    $paquete += '--pila-dinamica'
}
if ($Nxe3 -or $PilaDinamica) {
    $flags += '-DNXK_USUARIO_NXE3'
    $enlace += '--defsym=nxk_nxe3=1'
    $paquete += '--nxe3'
}
Z cc @flags -c "$dir/programa.c" -o "$dir/programa.o"
Z cc @flags -c lenguaje/runtime_usuario.c -o "$dir/runtime.o"
Z ld.lld --gc-sections @enlace -T lenguaje/usuario.ld "$dir/runtime.o" "$dir/programa.o" -o "$dir/programa.elf"
Z ld.lld --gc-sections @enlace -T lenguaje/usuario.ld --oformat=binary "$dir/runtime.o" "$dir/programa.o" -o "$dir/programa.bin"

if (!$Salida) { $Salida="$dir/programa.nxe" }
$padre=Split-Path $Salida -Parent
if ($padre) { New-Item -ItemType Directory -Force $padre | Out-Null }
& $python lenguaje/empaquetar_usuario.py "$dir/programa.elf" "$dir/programa.bin" $Salida @paquete
if ($LASTEXITCODE -ne 0) { throw 'No se pudo crear el NXE de usuario.' }
