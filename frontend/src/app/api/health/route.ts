import { NextResponse } from 'next/server';

export async function GET() {
  return NextResponse.json({
    service: 'pokox-frontend',
    status: 'ok',
    timestamp: new Date().toISOString(),
  });
}
