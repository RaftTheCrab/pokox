import { NextResponse } from 'next/server';

export async function GET() {
  const baseUrl = process.env.POKOX_DOWNLOAD_BASE_URL ?? null;

  return NextResponse.json({
    windows: {
      url: baseUrl ? `${baseUrl}/PokoX-Win64.zip` : null,
      sha256: process.env.POKOX_WIN64_SHA256 ?? null,
    },
    android: {
      url: baseUrl ? `${baseUrl}/app-release.apk` : null,
      sha256: process.env.POKOX_ANDROID_SHA256 ?? null,
    },
    studio: {
      url: baseUrl ? `${baseUrl}/PokoStudio-Win64.zip` : null,
      sha256: process.env.POKOX_STUDIO_SHA256 ?? null,
    },
  });
}
