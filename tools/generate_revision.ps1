param(
    [Parameter(Mandatory = $true)]
    [string]$RepoRoot,
    [Parameter(Mandatory = $true)]
    [string]$Output
)

$ErrorActionPreference = 'Stop'

$revShort = 'dev'
$revHash = 'unknown'
$revNum = 0
$revFull = 'dev'

$exePathspecs = @(
    '*.cpp', '*.c', '*.cc', '*.cxx', '*.h', '*.hpp', '*.inl', '*.rc',
    ':!docs/**', ':!.agents/**', ':!.github/**', ':!GameDirectory/**'
)

try {
    $gitCmd = Get-Command git -ErrorAction SilentlyContinue
    if ($null -ne $gitCmd -and (Test-Path (Join-Path $RepoRoot '.git'))) {
        $prevPref = $ErrorActionPreference
        $ErrorActionPreference = 'Continue'

        $shaOut = & git -C $RepoRoot rev-parse --short=7 HEAD 2>$null
        if ($LASTEXITCODE -eq 0 -and -not [string]::IsNullOrWhiteSpace($shaOut)) {
            $revHash = $shaOut.Trim()
        }

        # Only mark dirty when tracked .exe C/C++/resource source files have uncommitted edits.
        $statusArgs = @('-C', $RepoRoot, 'status', '--porcelain', '--untracked-files=no', '--') + $exePathspecs
        $statusOut = & git @statusArgs 2>$null
        $isDirty = ($LASTEXITCODE -eq 0 -and -not [string]::IsNullOrWhiteSpace(($statusOut -join '')))
        $dirtySuffix = if ($isDirty) { '*' } else { '' }

        $descOut = & git -C $RepoRoot describe --tags --match "r[0-9]*" --long 2>$null
        $descOk = ($LASTEXITCODE -eq 0 -and -not [string]::IsNullOrWhiteSpace($descOut))

        if ($descOk) {
            $desc = $descOut.Trim()
            if ($desc -match '^r(\d+)-(\d+)-g([0-9a-fA-F]+)$') {
                $revNum = [int]$Matches[1]
                $ahead = [int]$Matches[2]
                $revHash = $Matches[3]

                # Ignore non-.exe commits (docs, workflows, INI/XML) since the last rXXXX tag,
                # matching .github/workflows/auto-rev-tag.yml.
                if ($ahead -gt 0) {
                    $logArgs = @('-C', $RepoRoot, 'log', '--format=%H', "r$revNum..HEAD", '--') + $exePathspecs
                    $exeCommits = @(& git @logArgs 2>$null | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
                    if ($LASTEXITCODE -eq 0) {
                        $ahead = $exeCommits.Count
                    }
                }

                if ($ahead -eq 0) {
                    $revShort = "r$revNum$dirtySuffix"
                } else {
                    $revShort = "r$revNum+$ahead$dirtySuffix"
                }
                $revFull = "$revShort ($revHash)"
            }
        } elseif ($revHash -ne 'unknown') {
            $revShort = "g$revHash$dirtySuffix"
            $revFull = "$revShort"
        }

        $ErrorActionPreference = $prevPref
    }
} catch {
    # Keep safe fallback values so builds outside Git never fail.
}

# Enforce strict 15-char cap for CHAR8 czVersionNumber[16] / SAVED_GAME_HEADER::zGameVersionNumber[16]
if ($revShort.Length -gt 15) {
    $revShort = $revShort.Substring(0, 15)
}

# Clamp numeric revision to 16-bit Windows VERSIONINFO limit (0..65535)
if ($revNum -lt 0 -or $revNum -gt 65535) {
    $revNum = 0
}

$content = @"
// Auto-generated at build time by tools/generate_revision.ps1. Do not commit.
#ifndef JA2_GENERATED_REVISION_H
#define JA2_GENERATED_REVISION_H

#define JA2_REV_SHORT "$revShort"
#define JA2_REV_HASH "$revHash"
#define JA2_REV_NUM $revNum
#define JA2_REV_NUM_STR "$revNum"
#define JA2_REV_FULL "$revFull"

#endif // JA2_GENERATED_REVISION_H
"@

$outDir = Split-Path -Parent $Output
if (-not [string]::IsNullOrEmpty($outDir) -and -not (Test-Path $outDir)) {
    New-Item -ItemType Directory -Path $outDir -Force | Out-Null
}

$needsWrite = $true
if (Test-Path $Output) {
    $existing = Get-Content -Path $Output -Raw -ErrorAction SilentlyContinue
    if ($existing -eq ($content + "`r`n") -or $existing -eq ($content + "`n") -or $existing -eq $content) {
        $needsWrite = $false
    }
}

if ($needsWrite) {
    [System.IO.File]::WriteAllText($Output, $content + "`r`n", (New-Object System.Text.UTF8Encoding($false)))
}
