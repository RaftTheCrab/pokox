import { NextResponse } from 'next/server';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';

export async function GET() {
  return NextResponse.json(
    {
      service: 'pokox-frontend',
      status: 'ok',
      timestamp: new Date().toISOString(),
    },
    { headers: privateNoStoreHeaders() },
  );
}
