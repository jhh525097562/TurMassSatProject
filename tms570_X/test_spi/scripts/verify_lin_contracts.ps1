[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$checks = 0
function Assert-Check([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
    $script:checks++
}
function Read-Ast([string]$Name) {
    $tokens = $null
    $errors = $null
    $ast = [Management.Automation.Language.Parser]::ParseFile((Join-Path $PSScriptRoot $Name), [ref]$tokens, [ref]$errors)
    Assert-Check ($errors.Count -eq 0) "PowerShell syntax: $Name"
    return $ast
}
$buildAst = Read-Ast 'build_firmware.ps1'
$boardAst = Read-Ast 'board.ps1'
$hardwareAst = Read-Ast 'test_gui_hardware.ps1'
foreach ($ast in @($boardAst, $hardwareAst)) {
    $port = @($ast.ParamBlock.Parameters | Where-Object { $_.Name.VariablePath.UserPath -eq 'Port' })
    Assert-Check ($port.Count -eq 1 -and $port[0].DefaultValue.SafeGetValue() -eq 'COM47') 'Verified MCU LIN host port default must be COM47'
}

# Evaluate only configuration assignments, never compiler, packaging or I/O commands.
$assignments = @{}
foreach ($statement in $buildAst.EndBlock.Statements) {
    if ($statement -is [Management.Automation.Language.AssignmentStatementAst]) {
        $assignments[$statement.Left.Extent.Text] = [scriptblock]::Create($statement.Extent.Text)
    }
}
$CgtRoot = 'unused-compiler'
$compiler = 'unused-compiler'
$build = 'unused-build'
$elf = 'unused-elf'
$map = 'unused-map'
$xml = 'unused-xml'
$objects = @()
$sources = @()
$configs = @{}
foreach ($Variant in @('default', 'bench', 'slave_lin', 'master_legacy')) {
    . $assignments['$slave']
    . $assignments['$common']
    . $assignments['$link']
    . $assignments['$metadata']
    $expectedSlave = if ($Variant -in @('bench', 'slave_lin')) { 1 } else { 0 }
    Assert-Check ($metadata.variant -eq $Variant -and $metadata.spi2Slave -eq $expectedSlave) "$Variant role"
    Assert-Check ($metadata.uart -eq 'LIN_UART' -and $metadata.uartPeripheral -eq 'scilinREG' -and $metadata.uartBaud -eq 115200 -and $metadata.uartFormat -eq '8N1') "$Variant LIN contract"
    Assert-Check (-not $metadata.Contains('uartLegacy') -and -not (@($common + $link) -match 'TEST_SPI_UART_LEGACY')) "$Variant removed UART selector"
    Assert-Check ($common -contains "--define=TEST_SPI_SPI2_SLAVE=$expectedSlave" -and $link -contains "--define=TEST_SPI_SPI2_SLAVE=$expectedSlave") "$Variant compiler/linker role"
    $configs[$Variant] = $metadata
}

# Isolate the actual board metadata/hash guard with in-memory manifest/hash inputs.
# No board script, SerialPort, DSS, JTOOL, compiler or packager is invoked.
$guardAst = @($boardAst.EndBlock.Statements | Where-Object {
    $_ -is [Management.Automation.Language.IfStatementAst] -and $_.Extent.Text -match '\$manifest = Get-Content'
})
Assert-Check ($guardAst.Count -eq 1) 'Board guard must be independently testable before hardware access'
$guard = [scriptblock]::Create($guardAst[0].Extent.Text)
function Get-Content { param($LiteralPath, [switch]$Raw) return $script:manifestJson }
function Get-FileHash { param($LiteralPath, $Algorithm) return [pscustomobject]@{Hash=$script:actualHash} }
foreach ($Action in @('flash', 'inspect', 'reset', 'verify')) {
    foreach ($scenario in @('valid', 'default', 'alias', 'old-metadata', 'old-define', 'peripheral', 'baud', 'format', 'role-flag', 'hash')) {
        $candidate = $configs['bench'] | ConvertTo-Json -Depth 6 | ConvertFrom-Json
        $script:actualHash = '0123'
        switch ($scenario) {
            'default' { $candidate.spi2Slave = 0 }
            'alias' { $candidate.variant = 'slave_lin' }
            'old-metadata' { $candidate | Add-Member -NotePropertyName uartLegacy -NotePropertyValue 1; $candidate.PSObject.Properties.Remove('uart') }
            'old-define' { $candidate.compileFlags += '--define=TEST_SPI_UART_LEGACY=1' }
            'peripheral' { $candidate.uartPeripheral = 'sciREG' }
            'baud' { $candidate.uartBaud = 9600 }
            'format' { $candidate.uartFormat = '7E1' }
            'role-flag' { $candidate.linkFlags = @('--define=TEST_SPI_SPI2_SLAVE=0') }
            'hash' { $script:actualHash = '4567' }
        }
        $script:manifestJson = @{appBuild=$candidate; imageSha256='0123'} | ConvertTo-Json -Depth 6
        $failure = $null
        try { . $guard } catch { $failure = $_.Exception.Message }
        if ($scenario -eq 'valid') { Assert-Check ($null -eq $failure) "$Action rejected current bench: $failure" }
        elseif ($scenario -eq 'hash') { Assert-Check ($failure -eq 'Image hash mismatch') "$Action accepted altered HEX hash" }
        else { Assert-Check ($failure -like 'Rebuild bench:*') "$Action accepted invalid $scenario metadata: $failure" }
    }
}
Write-Output "LIN CONTRACTS PASS: $checks assertions; configuration/board guards only, no firmware build or hardware access."
