# OD-8: add withFreshRead to the three test files' pg mocks.
$ErrorActionPreference = 'Stop'
$tests = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko\frontend\tests\unit'

# store.test.ts uses fakeClient; the other two use a bare { query: fakeQuery } pool.
$f1 = Join-Path $tests 'store.test.ts'
$t1 = [IO.File]::ReadAllText($f1)
$old1 = "vi.mock('@/lib/server/pg', () => ({
  getPool: () => fakePool,
  ensureSchema: async () => undefined,
  resetPoolForTests: () => undefined,
}));"
$new1 = "vi.mock('@/lib/server/pg', () => ({
  getPool: () => fakePool,
  ensureSchema: async () => undefined,
  resetPoolForTests: () => undefined,
  withFreshRead: async <T,>(fn: (c: typeof fakeClient) => Promise<T>) => fn(fakeClient),
}));"
if (-not $t1.Contains($old1)) { Write-Output 'FAIL: store.test.ts factory not found'; exit 1 }
[IO.File]::WriteAllText($f1, $t1.Replace($old1, $new1))
Write-Output 'store.test.ts OK'

foreach ($name in @('account-link.test.ts', 'chat-store.test.ts')) {
  $f = Join-Path $tests $name
  $t = [IO.File]::ReadAllText($f)
  $old = "vi.mock('@/lib/server/pg', () => ({
  getPool: () => ({ query: fakeQuery }),
  ensureSchema: async () => undefined,
  resetPoolForTests: () => undefined,
}));"
  $new = "vi.mock('@/lib/server/pg', () => ({
  getPool: () => ({ query: fakeQuery }),
  ensureSchema: async () => undefined,
  resetPoolForTests: () => undefined,
  withFreshRead: async <T,>(fn: (c: { query: typeof fakeQuery }) => Promise<T>) => fn({ query: fakeQuery }),
}));"
  if (-not $t.Contains($old)) { Write-Output ('FAIL: ' + $name + ' factory not found'); exit 1 }
  [IO.File]::WriteAllText($f, $t.Replace($old, $new))
  Write-Output ($name + ' OK')
}
