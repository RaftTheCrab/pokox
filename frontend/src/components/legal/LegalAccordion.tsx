'use client';

import { useMemo, useState } from 'react';
import { MarkdownView } from '@/lib/markdown/MarkdownView';

interface DocSection {
  title: string;
  body: string;
}

function splitMarkdownSections(content: string): { intro: string; sections: DocSection[] } {
  const normalized = content.replace(/\r\n/g, '\n');
  const lines = normalized.split('\n');
  const introLines: string[] = [];
  const sections: DocSection[] = [];
  let current: DocSection | null = null;

  for (const line of lines) {
    const match = /^##\s+(.+)$/.exec(line.trim());
    if (match) {
      if (current) {
        sections.push({ title: current.title, body: current.body.trim() });
      }
      // Strip leading "1. " / "2) " numbering so the green circle badge never duplicates it
      const cleanTitle = match[1].trim().replace(/^\d+[.)]\s+/, '').replace(/^Section\s+\d+\s*[:.-]\s*/i, '');
      current = { title: cleanTitle, body: '' };
    } else if (current) {
      current.body += line + '\n';
    } else {
      introLines.push(line);
    }
  }
  if (current) {
    sections.push({ title: current.title, body: current.body.trim() });
  }
  return { intro: introLines.join('\n').trim(), sections };
}

export function LegalAccordion({ content }: { content: string }) {
  const { intro, sections } = useMemo(() => splitMarkdownSections(content), [content]);
  const [openIndices, setOpenIndices] = useState<Set<number>>(() => new Set([0]));

  if (sections.length < 2) {
    return <MarkdownView content={content} />;
  }

  function toggle(index: number) {
    setOpenIndices((prev) => {
      const next = new Set(prev);
      if (next.has(index)) next.delete(index);
      else next.add(index);
      return next;
    });
  }

  const allOpen = openIndices.size === sections.length;

  function toggleAll() {
    if (allOpen) {
      setOpenIndices(new Set());
    } else {
      setOpenIndices(new Set(sections.map((_, i) => i)));
    }
  }

  return (
    <div style={{ display: 'flex', flexDirection: 'column', gap: '1.1rem' }}>
      {intro && (
        <div>
          <MarkdownView content={intro} />
        </div>
      )}

      <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: '0.75rem' }}>
        <span style={{ fontSize: '0.75rem', color: 'var(--poko-text-muted)', fontWeight: 600 }}>
          {sections.length} sections
        </span>
        <button
          type="button"
          onClick={toggleAll}
          className="poko-btn poko-btn-ghost"
          style={{ height: 26, fontSize: '0.72rem', padding: '0 0.65rem' }}
        >
          {allOpen ? 'Collapse all' : 'Expand all'}
        </button>
      </div>

      <div className="legal-accordion-list">
        {sections.map((section, idx) => {
          const isOpen = openIndices.has(idx);
          return (
            <div key={section.title} className="legal-accordion">
              <button
                type="button"
                className="legal-accordion-trigger"
                aria-expanded={isOpen}
                onClick={() => toggle(idx)}
              >
                <span className="legal-accordion-badge" aria-hidden="true">
                  {idx + 1}
                </span>
                <span style={{ flex: 1, minWidth: 0 }}>{section.title}</span>
                <svg
                  width={16}
                  height={16}
                  viewBox="0 0 24 24"
                  fill="none"
                  stroke="currentColor"
                  strokeWidth={2}
                  strokeLinecap="round"
                  strokeLinejoin="round"
                  aria-hidden="true"
                  style={{
                    flexShrink: 0,
                    opacity: 0.7,
                    transform: isOpen ? 'rotate(180deg)' : 'rotate(0deg)',
                    transition: 'transform 150ms ease',
                  }}
                >
                  <path d="m6 9 6 6 6-6" />
                </svg>
              </button>
              {isOpen && (
                <div className="legal-accordion-body">
                  <MarkdownView content={section.body} />
                </div>
              )}
            </div>
          );
        })}
      </div>
    </div>
  );
}
