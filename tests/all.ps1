$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$flags = @('-std=c99', '-O2', '-Wall', '-Wextra', '-Werror', '-pedantic-errors')
$core = @('src\core\memory\arena.c', 'src\core\string\strings.c', 'src\core\utf8\utf8.c')
Push-Location $root
try {
    & mingw32-make -B -C src "CFLAGS=$($flags -join ' ')"
    if ($LASTEXITCODE -ne 0) { throw 'Compiler build failed' }
    foreach ($suite in 'core', 'lexer', 'ast') {
        $exe = Join-Path ([IO.Path]::GetTempPath()) "sycthe-$suite-$([guid]::NewGuid()).exe"
        $sources = @("tests\$suite.c") + $core
        if ($suite -ne 'core') { $sources += 'src\frontend\lexer.c' }
        if ($suite -eq 'ast') {
            $sources += @('src\frontend\ast.c', 'src\frontend\parser.c', 'src\frontend\semantic.c')
        }
        try {
            & gcc @flags @sources -o $exe
            if ($LASTEXITCODE -ne 0) { throw "$suite build failed" }
            & $exe
            if ($LASTEXITCODE -ne 0) { throw "$suite tests failed" }
            Write-Output "$suite tests passed"
        } finally {
            if (Test-Path -LiteralPath $exe) { Remove-Item -LiteralPath $exe }
        }
    }
    & "$PSScriptRoot\native.ps1"
    if ($LASTEXITCODE -ne 0) { throw 'Native tests failed' }
} finally {
    Pop-Location
}
