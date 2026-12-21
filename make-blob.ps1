param([string]$In, [string]$Out, [string]$Name)
$bytes = [System.IO.File]::ReadAllBytes((Resolve-Path $In))
$sb = New-Object System.Text.StringBuilder
[void]$sb.AppendLine("#include <stddef.h>")
[void]$sb.AppendLine("const unsigned char ${Name}_data[] = {")
$chunk = 24
for ($i = 0; $i -lt $bytes.Length; $i += $chunk) {
  $end = [Math]::Min($i + $chunk, $bytes.Length)
  $parts = @()
  for ($j = $i; $j -lt $end; $j++) { $parts += ("0x{0:x2}" -f $bytes[$j]) }
  [void]$sb.AppendLine(($parts -join ",") + ",")
}
[void]$sb.AppendLine("};")
[void]$sb.AppendLine("const unsigned char ${Name}_end[] = { 0 };")
[System.IO.File]::WriteAllText((Join-Path (Get-Location) $Out), $sb.ToString())
Write-Host "blob $Out from $In : $($bytes.Length) bytes"
