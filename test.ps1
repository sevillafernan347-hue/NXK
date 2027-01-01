# GUIA DE LECTURA NXK - test.ps1
# Construye una imagen de pruebas, arranca QEMU, verifica resultados y reconstruye la imagen normal.
# Contexto y orden de estudio: ver LEER-CODIGO.md en la carpeta principal.
param(
    [string]$FuenteUsuario = 'lenguaje/ejemplos/usuario.nxf',
    [string]$FuenteApp = 'lenguaje/ejemplos/hola.nxf',
    [ValidateRange(16, 31744)][int]$MemoryMiB = 64,
    [switch]$MemoryMatrix,
    [switch]$MemoriaAlta,
    [ValidateRange(0,10000)][int]$RondasEstabilidad = 0,
    [switch]$Uefi,
    [ValidateSet('Both','Legacy','Pae')][string]$X86Paging = 'Both',
    [ValidateSet('x86','x64')][string]$Architecture = 'x86',
    [ValidateRange(1,300)][int]$LimiteArranqueSegundos = 30
)
$ErrorActionPreference = 'Stop'
if ($Architecture -eq 'x86' -and $MemoryMiB -gt 4096) { throw 'El máximo x86 en QEMU es de 4096 MiB.' }
if ($MemoriaAlta -and ($Architecture -ne 'x64' -or !$MemoryMatrix)) {
    throw 'MemoriaAlta requiere -Architecture x64 -MemoryMatrix.'
}
$alta = @()
if ($MemoriaAlta) { $alta += '--memoria-alta' }
$root = $PSScriptRoot
if ($RondasEstabilidad -and $Architecture -ne 'x86') { throw 'La prueba de resistencia requiere x86.' }
if ($Architecture -eq 'x86') {
    & "$root\tools\python\python.exe" "$root\lenguaje\pruebas_paginas_hilos.py"
    if ($LASTEXITCODE -ne 0) { throw 'Fallo al compartir el asignador entre hilos.' }
    # El mismo controlador, con puertos simulados: errores que QEMU no inyecta.
    & "$root\tools\python\python.exe" "$root\lenguaje\pruebas_ata_estados.py"
    if ($LASTEXITCODE -ne 0) { throw 'Fallo de las pruebas host de estados ATA.' }
    & "$root\tools\python\python.exe" "$root\lenguaje\pruebas_persistencia_host.py"
    if ($LASTEXITCODE -ne 0) { throw 'Fallo de la confirmacion host de instantaneas.' }
    & "$root\tools\python\python.exe" "$root\lenguaje\pruebas_volumen_secuencial.py"
    if ($LASTEXITCODE -ne 0) { throw 'Fallo de las pruebas host de tramos NXFS.' }
    & "$root\tools\python\python.exe" "$root\lenguaje\pruebas_volumen_extenso.py"
    if ($LASTEXITCODE -ne 0) { throw 'Fallo de las pruebas host del formato NXFS2 extenso.' }
}
& "$root\build.ps1" -Test -FuenteUsuario $FuenteUsuario -FuenteApp $FuenteApp -Architecture $Architecture -Uefi:$Uefi
$buildDir = if ($Architecture -eq 'x86') { "$root\build\x86" } else { "$root\build" }
$qemuName = if ($Architecture -eq 'x86') { 'qemu-system-i386.exe' } else { 'qemu-system-x86_64.exe' }
$modeMarker = if ($Architecture -eq 'x86') { 'NXK: PROTECTED MODE 32 OK' } else { 'NXK: LONG MODE OK' }
$qemu = "$root\tools\qemu\$qemuName"
$sizes = if ($MemoryMatrix) { @(32, 64, 128, 1024) } else { @($MemoryMiB) }
if ($MemoryMatrix -and $Architecture -eq 'x64') { $sizes += @(1152, 2560, 3072, 5120, 9216) }
if ($MemoriaAlta) { $sizes += 17408 }
$modos = if ($Architecture -eq 'x64') { @('Long') } elseif ($X86Paging -eq 'Both') { @('Legacy','Pae') } else { @($X86Paging) }
$results = @()
foreach ($modo in $modos) {
$cpu = switch ($modo) {
    'Legacy' { 'qemu32,-pae,-nx' }
    'Pae' { 'qemu32,+pae,+nx' }
    'Long' { 'qemu64' }
}
foreach ($size in $sizes) {
$out = "$buildDir\test-serial-$modo-$size-MiB.log"
$err = "$buildDir\test-qemu-$modo-$size-MiB.log"
$argsQemu = @('-machine','pc','-accel','tcg','-cpu',$cpu,'-m',($size.ToString()+'M'),'-drive',('file="'+$buildDir+'\nxk-test.img",format=raw,if=ide,snapshot=on'),'-boot','c','-display','none','-serial','stdio','-monitor','none','-no-reboot','-device','isa-debug-exit,iobase=0xf4,iosize=0x04')
$recuperar = $Architecture -eq 'x64' -and $size -in 1152,5120,9216,17408
if ($recuperar) { $argsQemu += @('-smp','4') }
$info = New-Object System.Diagnostics.ProcessStartInfo
$info.FileName = $qemu
$info.Arguments = $argsQemu -join ' '
$info.WorkingDirectory = $root
$info.UseShellExecute = $false
$info.CreateNoWindow = $true
$info.RedirectStandardOutput = $true
$info.RedirectStandardError = $true
$process = New-Object System.Diagnostics.Process
$process.StartInfo = $info
$duracion = [System.Diagnostics.Stopwatch]::StartNew()
$null = $process.Start()
$readOut = $process.StandardOutput.ReadToEndAsync()
$readErr = $process.StandardError.ReadToEndAsync()
# Plazo del anfitrión para la imagen BIOS de autoprueba. No altera el PIT ni las IPI.
$agotado = !$process.WaitForExit(1000 * $LimiteArranqueSegundos)
$duracion.Stop()
if ($agotado) {
    if (!$process.HasExited) { $process.Kill() }
    $process.WaitForExit()
}
$log = $readOut.GetAwaiter().GetResult()
[IO.File]::WriteAllText($out, $log)
[IO.File]::WriteAllText($err, $readErr.GetAwaiter().GetResult())
if ($agotado) { throw "Tiempo agotado tras $LimiteArranqueSegundos s con $size MiB en $modo. Consulta $out y $err." }
if ($process.ExitCode -ne 33 -or $log -notmatch 'NXK: BOOT PASS' -or !$log.Contains($modeMarker) -or !$log.Contains('NXK: ESPANOL OK') -or !$log.Contains('NXK: NXE OK')) { throw "Fallo de arranque con $size MiB: $log" }
if ($Architecture -eq 'x86' -and !$log.Contains('NXK: PE32 OK')) { throw "Fallo del puente Win32: $log" }
if (!$log.Contains('NXK: FORMATOS OK')) { throw "Fallo al rechazar ejecutables incorrectos: $log" }
if (!$log.Contains('NXK: LLENADO OK') -or !$log.Contains('NXK: COPIA OK')) { throw "Fallo de las rutinas de memoria: $log" }
if (!$log.Contains('NXK: MOVER OK')) { throw "Fallo en copia con solapamiento: $log" }
if (!$log.Contains('NXK: HEAP LIMITES OK')) { throw "Fallo en limites del heap: $log" }
if ($Architecture -eq 'x86') {
    if (!$log.Contains('NXK: SALUD OK')) { throw "Fallo de integridad de memoria en $modo. Consulta $out." }
    $paginacion = if ($modo -eq 'Pae') { 'NXK: PAGINACION PAE NX' } else { 'NXK: PAGINACION CLASICA' }
    if (!$log.Contains($paginacion)) { throw "Paginacion incorrecta en $cpu con $size MiB. Se esperaba $paginacion." }
    if (!$log.Contains('NXK: MUTEX FIFO OK')) { throw 'Fallo de orden y cancelacion de mutex.' }
    if (!$log.Contains('NXK: MUTEX ROBUSTOS OK')) { throw 'Fallo de propiedad y recuperacion de mutex.' }
    if (!$log.Contains('NXK: SEMAFOROS OK')) { throw 'Fallo de sincronizacion con semaforos.' }
    if (!$log.Contains('NXK: METRICAS TAREAS OK')) { throw 'Fallo de contadores del planificador.' }
    if (!$log.Contains('NXK: CICLOS CRUZADOS OK')) { throw 'Fallo de deteccion de dependencias cruzadas.' }
    if (!$log.Contains('NXK: ENVIO CON PLAZO OK')) { throw 'Fallo de envio con espera de espacio.' }
    if (!$log.Contains('NXK: RESULTADOS TAREAS OK')) { throw 'Fallo de resultados y dependencias de tareas.' }
    if (!$log.Contains('NXK: ESPERA MENSAJES OK')) { throw 'Fallo de espera y despertar por mensajes.' }
    if (!$log.Contains('NXK: BUZONES FIFO OK')) { throw 'Fallo de comunicacion entre tareas.' }
    if (!$log.Contains('NXK: PLANIFICADOR OCHO TAREAS OK')) { throw 'Fallo del planificador reutilizable.' }
    if (!$log.Contains('NXK: PAGINACION ESTABLE OK')) { throw 'Fallo al preservar las tablas de paginas.' }
    if (!$log.Contains('NXK: DORMIR PROCESO OK')) { throw 'Fallo de espera de procesos.' }
    if (!$log.Contains('NXK: DEPENDENCIAS PROCESO OK')) { throw 'Fallo de espera de resultados y retencion de procesos.' }
    if (!$log.Contains('NXK: PREEMPCION CPL3 OK')) { throw 'Fallo del temporizador de procesos.' }
    if (!$log.Contains('NXK: PROCESOS COOPERATIVOS OK')) { throw 'Fallo de reanudacion de procesos.' }
    if (!$log.Contains('NXK: CANALES IPC OK')) { throw "Fallo de canales IPC: $log" }
    if (!$log.Contains('NXK: EJECUCION PRIVADA OK')) { throw 'Fallo de ejecucion en espacios privados.' }
    $paginasCuatroEspacios = if ($modo -eq 'Pae') { 20 } else { 16 }
    if (!$log.Contains("NXK: MAPAS 4 ESPACIOS 32 TURNOS: paginas=$paginasCuatroEspacios reconstrucciones=0")) {
        throw "Regresion en el coste de los espacios privados con $cpu y $size MiB."
    }
    if (!$log.Contains('NXK: RAICES TLB OK')) { throw 'Fallo del seguimiento de raíces privadas.' }
    if (!$log.Contains('NXK: RECORTE PILA OK')) { throw 'Fallo al recuperar páginas de pila.' }
    if (!$log.Contains('NXK: PILA DINAMICA OK')) { throw 'Fallo del crecimiento de pila NXE3.' }
    if (!$log.Contains('NXK: GUARDAS NXE3 OK')) { throw 'Fallo de guardas de pila NXE3.' }
    if (!$log.Contains('NXK: ESPACIOS PRIVADOS OK')) { throw 'Fallo de espacios privados.' }
    if (!$log.Contains('NXK: PCI INVENTARIO OK')) { throw 'Fallo del inventario PCI.' }
    if (!$log.Contains('NXK: ATA LECTURA OK')) { throw 'Fallo de lectura ATA.' }
    if (!$log.Contains('NXK: NEXTRY USUARIO OK')) { throw 'Fallo de NEXTRY en modo usuario.' }
    if (!$log.Contains('NXK: SERVICIOS USUARIO OK')) { throw 'Fallo de servicios de usuario.' }
    if (!$log.Contains('NXK: USUARIO RECUPERACION OK')) { throw 'Fallo de recuperacion de usuario.' }
    if (!$log.Contains('NXK: PAGINACION Y WP OK')) { throw 'Falta inicio de paginacion.' }
    if (!$log.Contains('NXK: RAM MAPA OK')) { throw 'Fallo del resumen del mapa BIOS.' }
    if (!$log.Contains('NXK: PAGINAS OK')) { throw "Fallo del gestor de paginas: $log" }
    if ($log -notmatch 'NXK: PAGINAS LIBRES: (\d+)' -or [int]$Matches[1] -lt (($size-10)*256)) { throw 'Cantidad de paginas inesperada.' }
    if ($log -notmatch 'NXK: RAM BIOS KiB: (\d+)') { throw 'Falta el mapa BIOS.' }
    $ramKiB=[int]$Matches[1]
    if ($ramKiB -lt ($size*1024-2048) -or $ramKiB -gt $size*1024) { throw "RAM BIOS inesperada: $ramKiB KiB para $size MiB" }
}
if ($Architecture -eq 'x64') {
    if ($recuperar -and (!$log.Contains('NXK: AP IPI REASIGNACION OK') -or !$log.Contains('NXK: AP CUARENTENA CR3 OK') -or !$log.Contains('NXK: BSP VIGILANCIA OK'))) { throw "No se comprobo la recuperacion de CPU: $log" }
    if (!$log.Contains('NXK: CPL3 X64 IRQ AISLAMIENTO OK') -or
        !$log.Contains('NXK: RELOJ IRQ X64 OK') -or !$log.Contains('NXK: TAREAS X64 OK') -or
        !$log.Contains('NXK: SONDAS X64 OK') -or
        !$log.Contains('NXK: PAGINAS OK') -or !$log.Contains('NXK: X64 WP NX OK') -or
        $log -notmatch 'NXK: PAGINAS LIBRES: (\d+)' -or [int]$Matches[1] -lt (([Math]::Min(31744,$size)-10)*256) -or
        [int]$Matches[1] -gt (([Math]::Min(31744,$size)-8)*256)) { throw "Fallo de memoria x64: $log" }
}
Write-Host "PRUEBA SUPERADA: NXK $Architecture, paginacion $modo, $size MiB de RAM virtual. QEMU: $($duracion.ElapsedMilliseconds) ms."
$results += [PSCustomObject]@{ architecture=$Architecture; memoryMiB=$size; cpu=$cpu; paging=$modo; firmware='BIOS'; boot='PASS'; exitCode=$process.ExitCode }
$process.Dispose()
}
}
if ($Architecture -eq 'x86' -and $MemoryMatrix) {
    & "$root\tools\python\python.exe" "$root\lenguaje\pruebas_e820_paginacion.py" --modo $X86Paging
    if ($LASTEXITCODE -ne 0) { throw 'Fallo al comprobar los limites E820 de las tablas.' }
}
$results | ConvertTo-Json | Set-Content -Encoding UTF8 "$buildDir\memory-test-results.json"
Write-Host "Verificado: arranque $Architecture, ejecucion C y heap basico. No es una prueba de toda la RAM ni de hardware fisico."
if ($Uefi) {
    $python = "$root\tools\python\python.exe"
    $prueba = "$root\lenguaje\pruebas_arranque_uefi.py"
    & $python $prueba --carpeta "$buildDir\uefi-prueba" --arquitectura $Architecture --autoprueba @alta
    if ($LASTEXITCODE) { throw 'Fallo de las autopruebas del kernel en UEFI.' }
}
& "$root\build.ps1" -FuenteUsuario $FuenteUsuario -FuenteApp $FuenteApp -Architecture $Architecture -Uefi:$Uefi
if ($Uefi) {
    & $python $prueba --carpeta "$buildDir\uefi" --arquitectura $Architecture
    if ($LASTEXITCODE) { throw 'Fallo de las pruebas del cargador UEFI.' }
}
if ($Architecture -eq 'x86' -and $MemoryMatrix) {
    & "$root\tools\python\python.exe" "$root\lenguaje\pruebas_acpi.py"
    if ($LASTEXITCODE) { throw 'Fallo de detección ACPI.' }
    # El laboratorio reutiliza los objetos normales, nunca el disco del usuario.
    & "$root\tools\python\python.exe" "$root\lenguaje\pruebas_tlb_hilos.py"
    if ($LASTEXITCODE) { throw 'Fallo del protocolo de raíces entre hilos.' }
    $opcionesSmp = @()
    if ($Uefi) { $opcionesSmp += '--uefi' }
    & "$root\tools\python\python.exe" "$root\lenguaje\pruebas_tlb_smp.py" @opcionesSmp
    if ($LASTEXITCODE) { throw 'Fallo del laboratorio SMP de memoria y ejecución CPL3.' }
}

if ($Architecture -eq 'x64' -and $MemoryMatrix) {
    & "$root\tools\python\python.exe" "$root\lenguaje\pruebas_paginas_hilos.py" --x64
    if ($LASTEXITCODE) { throw 'Fallo de las pruebas nativas de marcos altos.' }
    & "$root\tools\python\python.exe" "$root\lenguaje\pruebas_memoria_x64.py" @alta
    if ($LASTEXITCODE) { throw 'Fallo de memoria x64 en la consola normal.' }
    & "$root\build.ps1" -Architecture x64 -ExceptionTest -ExceptionVector 314 -Uefi:$Uefi
    & "$root\build.ps1" -Architecture x64 -PruebaRelevo -Uefi:$Uefi
    $apps = @('--relevo') + $alta
    if ($Uefi) { $apps += '--uefi' }
    & "$root\tools\python\python.exe" "$root\lenguaje\pruebas_apps_x64.py" @apps
    if ($LASTEXITCODE) { throw 'Fallo de aplicaciones NX64 o reparto entre CPU.' }
    $opcionesFallo = @()
    if ($Uefi) { $opcionesFallo += '--uefi' }
    & "$root\tools\python\python.exe" "$root\lenguaje\pruebas_excepciones_x64.py" @opcionesFallo
    if ($LASTEXITCODE) { throw 'Fallo de la pila de emergencia x64.' }
}

if ($RondasEstabilidad) {
    $opciones = @('--rondas', $RondasEstabilidad)
    if ($Uefi) { $opciones += '--uefi' }
    & "$root\tools\python\python.exe" "$root\lenguaje\pruebas_estabilidad.py" @opciones
    if ($LASTEXITCODE) { throw 'Fallo de resistencia de la consola x86.' }
}
