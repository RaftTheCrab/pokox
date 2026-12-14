import { NextResponse } from 'next/server';

export async function GET() {
  return NextResponse.json({
    overall: 'Operational',
    checkedAt: new Date().toISOString(),
    slotCap: 20,
    regions: [
      { id: 'ap-mnl', name: 'Asia-Pacific (Manila)', status: 'Operational', ccu: 18, cap: 20 },
      { id: 'na-us', name: 'North America', status: 'Operational', ccu: 12, cap: 20 },
      { id: 'eu-de', name: 'Europe', status: 'Standby', ccu: 0, cap: 20 },
    ],
  });
}
