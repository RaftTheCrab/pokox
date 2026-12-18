Set-Location "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
$ErrorActionPreference = "Continue"
$sha = git rev-parse HEAD
"head=$sha"
$remote = git ls-remote origin chore/hf-space-pg-connection
"remote=$remote"
if ($remote -notmatch $sha) {
  "pushing..."
  $out = cmd /c "git push origin chore/hf-space-pg-connection 2>&1"
  $out | Where-Object { $_ -notmatch "HF_TOKEN" }
  "push_exit=$LASTEXITCODE"
} else {
  "already_pushed"
}
