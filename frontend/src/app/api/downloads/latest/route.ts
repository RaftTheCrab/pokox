import { NextResponse } from 'next/server';

export async function GET() {
  const baseUrl = process.env.POKOX_DOWNLOAD_BASE_URL ?? null;

  return NextResponse.json({
    windows: {
      url: baseUrl ? `${baseUrl}/PokoX-Win64.zip` : null,
      sha256: process.env.POKOX_WIN64_SHA256 ?? null,
      // D4: the minisign-compatible Ed25519 signature over the ZIP
      // (base64 body of PokoX-Win64.zip.minisig), set by
      // tools/release/sign-release.ps1 after it verifies the artifact.
      signature: process.env.POKOX_WIN64_SIGNATURE ?? null,
    },
    android: {
      url: baseUrl ? `${baseUrl}/app-release.apk` : null,
      sha256: process.env.POKOX_ANDROID_SHA256 ?? null,
      signature: process.env.POKOX_ANDROID_SIGNATURE ?? null,
    },
    studio: {
      url: baseUrl ? `${baseUrl}/PokoStudio-Win64.zip` : null,
      sha256: process.env.POKOX_STUDIO_SHA256 ?? null,
      signature: process.env.POKOX_STUDIO_SIGNATURE ?? null,
    },
  });
}
