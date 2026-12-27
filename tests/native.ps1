$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$compiler = Join-Path $root 'src\sycthe.exe'
function Assert-Rejected([string]$expected) {
    # Capture expected compiler stderr even under Windows PowerShell 5.1.
    $ErrorActionPreference = 'Continue'
    $messages = & $compiler --check test.syth 2>&1
    if ($LASTEXITCODE -ne 1 -or ($messages -join "`n") -notmatch $expected) {
        throw "Expected diagnostic '$expected', got: $messages"
    }
}

function Assert-RuntimeError([string]$expected, [string[]]$inputs) {
    $ErrorActionPreference = 'Continue'
    $messages = & .\program.exe @inputs 2>&1
    if ($LASTEXITCODE -ne 1 -or ($messages -join "`n") -notmatch $expected) {
        throw "Expected runtime error '$expected', got: $messages"
    }
}

$temp = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid()))
Push-Location $temp.FullName
try {
    $pathBeforeCheck = $env:PATH
    try {
        $env:PATH = $env:SystemRoot + '\System32'
        & $compiler --check (Join-Path $root 'example\keywords.syth')
        if ($LASTEXITCODE -ne 0 -or (Test-Path .\program.exe)) { throw 'Check-only mode requires GCC or produced an executable' }
    } finally {
        $env:PATH = $pathBeforeCheck
    }

    [IO.File]::WriteAllBytes((Join-Path $temp.FullName 'test.syth'), [byte[]]@())
    Assert-Rejected 'test.syth:1:1: error: missing proc main'
    "proc main() {`n    return missing;`n}" | Set-Content test.syth -Encoding ASCII
    Assert-Rejected "test.syth:2:12: error: unknown name 'missing'"
    'proc main() { return false; }' | Set-Content test.syth -Encoding ASCII
    Assert-Rejected 'test.syth:1:22: error: expected int, got bool'
    'proc add(x int, y int) int { return x+y; } proc main() { return add(1); }' | Set-Content test.syth -Encoding ASCII
    Assert-Rejected 'too few arguments'
    'proc main() { return main(1); }' | Set-Content test.syth -Encoding ASCII
    Assert-Rejected 'too many arguments'
    'proc main() { return; }' | Set-Content test.syth -Encoding ASCII
    Assert-Rejected 'expected a return value'
    'proc run() { return 1; } proc main() { return 0; }' | Set-Content test.syth -Encoding ASCII
    Assert-Rejected 'procedure has no result type'
    $name = [char]0x03bb
    "proc main() { $name := 1; return z; }" | Set-Content test.syth -Encoding UTF8
    Assert-Rejected "test.syth:1:30: error: unknown name 'z'"

    & $compiler (Join-Path $root 'example\main.syth')
    if ($LASTEXITCODE -ne 0) { throw 'Example failed to compile' }
    $result = & .\program.exe 19 23
    if ($LASTEXITCODE -ne 0 -or $result -ne '42') { throw 'Wrong example result' }
    Assert-RuntimeError 'integer overflow' @('2147483647', '1')
    Assert-RuntimeError 'expected 2 integer arguments' @('1')
    Assert-RuntimeError 'expected a 32-bit integer' @('1', '42x')

    'proc main(x int) int { return -(x + 2) * 3 + 20 / 2 / 5; }' | Set-Content test.syth -Encoding ASCII
    & $compiler test.syth
    if ($LASTEXITCODE -ne 0) { throw 'Arithmetic failed to compile' }
    $result = & .\program.exe 3
    if ($LASTEXITCODE -ne 0 -or $result -ne '-13') { throw 'Wrong precedence or associativity' }

    'proc main() { return -2147483648 + 1; }' | Set-Content test.syth -Encoding ASCII
    & $compiler test.syth
    if ($LASTEXITCODE -ne 0) { throw 'Minimum int failed to compile' }
    $result = & .\program.exe
    if ($LASTEXITCODE -ne 0 -or $result -ne '-2147483647') { throw 'Wrong minimum int result' }

    & $compiler --check (Join-Path $root 'example\main.syth')
    if ($LASTEXITCODE -ne 0) { throw 'Check failed with existing output' }
    $result = & .\program.exe
    if ($LASTEXITCODE -ne 0 -or $result -ne '-2147483647') { throw 'Check overwrote previous output' }

    & $compiler (Join-Path $root 'example\keywords.syth')
    if ($LASTEXITCODE -ne 0) { throw 'Keyword example failed to compile' }
    $result = & .\program.exe 2
    if ($LASTEXITCODE -ne 0 -or $result -ne '51') { throw 'Wrong value path or cleanup order' }
    $result = & .\program.exe -1
    if ($LASTEXITCODE -ne 0 -or $result -ne '-1') { throw 'Wrong error variant' }

    @'
proc main() {
    const Stop = 1 + 1;
    n := 0;
    for n < 10 {
        later n += 1;
        if n == Stop { break; }
    }
    switch n {
        case Stop - 2: n = 100;
        default: n *= 2;
    }
    later n = 0;
    return n;
}
'@ | Set-Content test.syth -Encoding ASCII
    & $compiler test.syth
    if ($LASTEXITCODE -ne 0) { throw 'Loop and defer test failed to compile' }
    $result = & .\program.exe
    if ($LASTEXITCODE -ne 0 -or $result -ne '6') { throw 'Wrong loop cleanup or return value' }

    @'
union Choice { int, bool }
proc main(x int) {
    v := Choice(false);
    if x != 0 && 10 / x > 0 { v = x; }
    return v.as(int);
}
'@ | Set-Content test.syth -Encoding ASCII
    & $compiler test.syth
    if ($LASTEXITCODE -ne 0) { throw 'Primitive union failed to compile' }
    $result = & .\program.exe 2
    if ($LASTEXITCODE -ne 0 -or $result -ne '2') { throw 'Wrong reassigned variant' }
    Assert-RuntimeError 'wrong union variant' @('0')

    & $compiler (Join-Path $root 'example\utf8.syth')
    if ($LASTEXITCODE -ne 0) { throw 'Unicode example failed to compile' }
    $result = & .\program.exe
    if ($LASTEXITCODE -ne 0 -or $result -ne '8') { throw 'Wrong Unicode length or equality' }

    @'
proc main() {
    x := "a\0b";
    if x != "a\0c" && x.length == 3 { return x.bytes; }
    return -1;
}
'@ | Set-Content test.syth -Encoding UTF8
    & $compiler test.syth
    if ($LASTEXITCODE -ne 0) { throw 'Escaped string failed to compile' }
    $result = & .\program.exe
    if ($LASTEXITCODE -ne 0 -or $result -ne '3') { throw 'Truncated string at NUL' }

    $prefix = [Text.Encoding]::UTF8.GetBytes("proc main() { return 1; }`n//")
    [IO.File]::WriteAllBytes((Join-Path $temp.FullName 'test.syth'), [byte[]]($prefix + 0xc0 + 0xaf))
    Assert-Rejected 'test.syth:2:3: error: invalid UTF-8'

    & $compiler (Join-Path $root 'example\grammar.syth')
    if ($LASTEXITCODE -ne 0) { throw 'Grammar example failed to compile' }
    $result = & .\program.exe 0
    if ($LASTEXITCODE -ne 0 -or $result -ne '127757') { throw 'Incorrect four-byte scalar' }
    $result = & .\program.exe 2
    if ($LASTEXITCODE -ne 0 -or $result -ne '50') { throw 'Incorrect index after multibyte scalar' }
    Assert-RuntimeError 'string index out of range' @('-1')
    Assert-RuntimeError 'string index out of range' @('100')

    @'
const Rate = 1.25f;
const Factor = 2.5;
const Negative = -2.5;
const Tax = 0.10d + 0.20d;
struct Box { x int }
proc scale(x float) float { return x * Rate; }
proc halve(x double) double { return x / Factor; }
proc main() {
    n := -1d;
    n /= 3d;
    nested := "${"x${Box{x: 42}.x}"}";
    s := "${scale(2f)} ${halve(5.0)} ${Tax} ${n} ${nested} \${literal}";
    if Negative == -Factor && s == "2.5 2 0.3000 -0.3333 x42 \${literal}" { return "ok"[1]; }
    return -1;
}
'@ | Set-Content test.syth -Encoding ASCII
    & $compiler test.syth
    if ($LASTEXITCODE -ne 0) { throw 'Typed interpolation failed to compile' }
    $result = & .\program.exe
    if ($LASTEXITCODE -ne 0 -or $result -ne '107') { throw 'Bad interpolation or numeric result' }

    @'
proc main(which int) {
    if which == 1 {
        d := 214748.3647d;
        d += 0.0001d;
    } else if which == 2 {
        f := 0.0f;
        f = 1.0f / f;
    } else if which == 3 {
        r := 0.0;
        r = 1.0 / r;
    } else {
        price := 0d;
        price = 1d / price;
    }
    return 0;
}
'@ | Set-Content test.syth -Encoding ASCII
    & $compiler test.syth
    if ($LASTEXITCODE -ne 0) { throw 'Numeric boundary tests failed to compile' }
    Assert-RuntimeError 'integer overflow' @('1')
    foreach ($which in 2..4) {
        Assert-RuntimeError 'division by zero' @("$which")
    }

    @'
proc factorial(n int) int {
    if n <= 1 { return 1; }
    return n * factorial(n - 1);
}
proc main() {
    sum := 0;
    for i in range 5 {
        later sum += 1;
        switch i {
            case 1, 3: continue;
            default: sum += factorial(i);
        }
    }
    return sum;
}
'@ | Set-Content test.syth -Encoding ASCII
    & $compiler test.syth
    if ($LASTEXITCODE -ne 0) { throw 'Recursive loop test failed to compile' }
    $result = & .\program.exe
    if ($LASTEXITCODE -ne 0 -or $result -ne '32') { throw 'Incorrect recursion or deferred continue cleanup' }

    @'
const Max = 0X7fffFFFF;
proc main() {
    min := -0b10000000000000000000000000000000;
    return Max + min + 0x2D - 0B10;
}
'@ | Set-Content test.syth -Encoding ASCII
    & $compiler test.syth
    if ($LASTEXITCODE -ne 0) { throw 'Prefixed integers failed to compile' }
    $result = & .\program.exe
    if ($LASTEXITCODE -ne 0 -or $result -ne '42') { throw 'Wrong prefixed integer result' }

    & $compiler (Join-Path $root 'example\collections.syth')
    if ($LASTEXITCODE -ne 0) { throw 'Collections example failed to compile' }
    $result = & .\program.exe
    if ($LASTEXITCODE -ne 0 -or $result -ne '42') { throw 'Wrong slice aliasing or map result' }

    @'
proc tail(a [3]int) []int {
    a[1] = 9;
    return a[1:];
}
proc main(i int) {
    a := [3]int{1,2,3};
    b := a;
    b[1] = 7;
    s := tail(a);
    xs := []int{};
    xs = append(xs, s[0]);
    m := map[int][]int{1: xs};
    alias := m;
    alias[2] = a[:2];
    delete(alias, 3);
    if i == 1 { return a[i+2]; }
    if i == 2 { return len(s[1:i+1]); }
    if i == 3 { delete(m, 1); return m[1][0]; }
    return m[1][0] + m[2][1] + b[1] + len(a) + len(s) + len(m);
}
'@ | Set-Content test.syth -Encoding ASCII
    & $compiler test.syth
    if ($LASTEXITCODE -ne 0) { throw 'Collection lifetime test failed to compile' }
    $result = & .\program.exe 0
    if ($LASTEXITCODE -ne 0 -or $result -ne '25') { throw 'Wrong array copy, map alias or slice lifetime' }
    Assert-RuntimeError 'index out of range' @('1')
    Assert-RuntimeError 'slice bounds out of range' @('2')
    Assert-RuntimeError 'map key not found' @('3')

    @'
union Data { []int, bool }
proc main() {
    xs := []int{};
    for i in range 20000 { xs = append(xs, i); }
    a := [3]int{1, 2, 3};
    view := a[:2];
    a = [3]int{4, 5, 6};
    longer := append(view, 9);
    m := map[string]int{};
    m["count"] = len(m);
    d := Data(xs);
    if d.is([]int) && len(view) == 2 && len(longer) == 3 {
        return d.as([]int)[19999] + view[0] + a[2] + m["count"];
    }
    return 0;
}
'@ | Set-Content test.syth -Encoding ASCII
    & $compiler test.syth
    if ($LASTEXITCODE -ne 0) { throw 'Slice growth and assignment failed to compile' }
    $result = & .\program.exe
    if ($LASTEXITCODE -ne 0 -or $result -ne '20012') { throw 'Wrong slice capacity, union or map insertion order' }

    @'
proc main(mode int) {
    smallest := i64(-9223372036854775808);
    biggest := u64(18446744073709551615);
    a := i8(-128);
    b := u8(255);
    c := i16(-32768);
    d := u16(65535);
    e := i32(-2147483648);
    f := u32(4294967295);
    if mode == 1 { b += 1; }
    if mode == 2 { biggest += 1; }
    if mode == 3 { smallest -= 1; }
    if mode == 4 { return int(u8(c)); }
    if mode == 5 { return int(biggest); }
    if mode == 6 { return int(u8(256.0)); }
    if "${smallest}:${biggest}" != "-9223372036854775808:18446744073709551615" { return -1; }
    if a < 0 && 0 < d && e < 0 && f > 0 && float(b) == 255f {
        return int(double(decimal(42))) + int(-0.5);
    }
    return -2;
}
'@ | Set-Content test.syth -Encoding ASCII
    & $compiler test.syth
    if ($LASTEXITCODE -ne 0) { throw 'Sized integer test failed to compile' }
    $result = & .\program.exe 0
    if ($LASTEXITCODE -ne 0 -or $result -ne '42') { throw 'Wrong numeric conversion or integer representation' }
    foreach ($mode in 1,2,3,5) { Assert-RuntimeError 'integer overflow' @("$mode") }
    Assert-RuntimeError 'negative unsigned conversion' @('4')
    Assert-RuntimeError 'integer conversion out of range' @('6')

    foreach ($source in @(
        'proc main() { return int(u8(256)); }',
        'proc main() { return int(i8(-129)); }',
        'proc main() { return int(u64(18446744073709551616)); }',
        'proc main() { return int("42"); }',
        'proc main() { a := [1]int{1,2}; return 0; }',
        'proc main() { a := [2]int{1,2}; return a[2]; }',
        'proc main() { a := [2]int{1,2}; return len(a[2:1]); }',
        'proc main() { a := []int{}; a = append(a, true); return 0; }',
        'proc main() { m := map[string]int{}; return m[1]; }',
        'proc main() { m := map[[]int]int{}; return 0; }',
        'proc main() { return len(42); }',
        'proc main() { return 0x; }',
        'proc main() { return 0B; }',
        'proc main() { return 0X1G; }',
        'proc main() { return 0b102; }',
        'proc main() { return 0x80000000; }',
        'proc main() { return -0x80000001; }',
        '/* comment /* nested */ proc main() { return 0; }',
        'proc main() { x := "${}"; return 0; }',
        'proc main() { x := "${1"; return 0; }',
        'proc main() { x := 1.0 + 1.0f; return 0; }',
        'proc main() { x := 1.00001d; return 0; }',
        'proc main() { x := 214748.3648d; return 0; }',
        'proc main() { x := 1.5foo; return 0; }',
        'proc main() { return 1.0f.length; }',
        'proc main() { return "a"[1]; }',
        'proc main() { return "a"[false]; }',
        'proc main(x int) { if x > 0 { return 1; } }',
        'proc main(x int) { for { if x > 0 { break; } return 0; } }',
        'proc main(x int) { switch x { case 2: return 1; case 1 + 1: return 2; default: return 0; } }',
        'proc main() { x := "typed"; x = 1; return 0; }',
        'proc main() { return "not an int"; }',
        'proc main() { if "a" == 1 { return 0; } return 1; }',
        'proc main() { x := "\q"; return x.length; }',
        'proc main() { a := 1; b := 2; when (a) { a += b; } return a; }',
        'proc main() { const x = 1; x += 2; return x; }',
        'enum Kind { A } union Choice { int, bool } proc main() { v := Choice(Kind.A); return 0; }',
        'scope test; access test; proc main() { return 0; }',
        'proc main() { later { return 1; } return 0; }',
        'contract Op { proc f(x int) int; } proc main() { o := Op{f: main}; return 0; }',
        'proc main() { break; return 0; }',
        'proc main() { x := 1; }'
    )) {
        $source | Set-Content test.syth -Encoding ASCII
        Assert-Rejected 'test.syth:\d+:\d+: error:'
    }
} finally {
    Pop-Location
    Remove-Item -LiteralPath (Join-Path $temp.FullName 'program.exe'), (Join-Path $temp.FullName 'test.syth') -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $temp.FullName
}
Write-Output 'Native compiler tests passed'
exit 0
