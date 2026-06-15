$shaders = @(
    @{ src="shaders/4dgs_projection.comp"; dest="shaders/4dgs_projection.comp.spv"; var="gaussian_splat_comp" },
    @{ src="shaders/4dgs_bitonic_sort.comp"; dest="shaders/4dgs_bitonic_sort.comp.spv"; var="bitonic_sort_comp" },
    @{ src="shaders/4dgs_raster.vert"; dest="shaders/4dgs_raster.vert.spv"; var="splat_raster_vert" }
)

$header_content = @"
// =============================================================================
// ARBORIS AI OS — 4dgs_shaders.h
// Contém o bytecode SPIR-V compilado dos compute e vertex shaders do 4DGS.
// Gerado automaticamente por compile_4dgs_shaders.ps1.
// =============================================================================
#pragma once
#include <stdint.h>
#include <stddef.h>

"@

foreach ($s in $shaders) {
    Write-Host "Compilando $($s.src) -> $($s.dest)..." -ForegroundColor Yellow
    & glslangValidator -V $s.src -o $s.dest
    if ($LASTEXITCODE -ne 0) {
        Write-Error "Erro ao compilar $($s.src)"
        exit 1
    }
    
    $bytes = [System.IO.File]::ReadAllBytes((Resolve-Path $s.dest))
    $words = New-Object System.Collections.Generic.List[string]
    for ($i = 0; $i -lt $bytes.Length; $i += 4) {
        $word = [System.BitConverter]::ToUInt32($bytes, $i)
        $words.Add("0x" + $word.ToString("X8"))
    }
    
    $array_str = $words -join ", "
    $header_content += "const uint32_t $($s.var)_spv[] = {`n    $array_str`n};`n"
    $header_content += "const size_t $($s.var)_spv_len = $($words.Count);`n`n"
}

$dest_path = "android/app/src/main/cpp/modules/4dgs/4dgs_shaders.h"
[System.IO.File]::WriteAllText($dest_path, $header_content)
Write-Host "Cabeçalho $dest_path gerado com sucesso!" -ForegroundColor Green
