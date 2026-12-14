/** Original illustrative artwork, not gameplay screenshots. */
export function GameArtwork({ word, className = '' }: { word: string; className?: string }) {
  if (word !== 'bakery' && word !== 'playground') {
    return <div className={`game-artwork game-artwork-fallback ${className}`} aria-hidden="true">PX</div>;
  }
  const bakery = word === 'bakery';
  return (
    <svg className={`game-artwork ${className}`} viewBox="0 0 800 480" fill="none" aria-hidden="true" preserveAspectRatio="xMidYMid slice">
      <rect width="800" height="480" fill={bakery ? '#9ecfc8' : '#acbedb'} />
      <circle cx="650" cy="85" r="49" fill={bakery ? '#ffebba' : '#f1e8cc'} />
      <path d="M-30 290 120 210l110 70 180-106 180 84 123-65 130 75v240H-30z" fill={bakery ? '#78aaa0' : '#8d9fbe'} />
      <path d="M-30 340 190 265l140 85 190-65 130 23 180-66v250H-30z" fill={bakery ? '#5b8e7b' : '#7485a6'} />
      <ellipse cx="410" cy="404" rx="282" ry="39" fill={bakery ? '#315e55' : '#4b5677'} opacity=".26" />
      <path d="m102 347 321-86 287 101-321 94z" fill={bakery ? '#b5c89b' : '#cad3dc'} />
      <path d="m102 347 287 92 321-77v19l-321 89-287-94z" fill={bakery ? '#80976c' : '#879cae'} />
      {bakery ? <>
        <path d="m225 170 227-34 142 57-228 48z" fill="#ed986e" />
        <path d="m225 170 141 51v160l-141-54z" fill="#d9b88a" />
        <path d="m366 221 228-45v154l-228 51z" fill="#f3dbab" />
        <path d="m210 163 239-42 160 64-243 50z" fill="#af4841" />
        <path d="m210 163 156 60v12l-156-56z" fill="#853b3a" />
        <path d="m366 223 243-50v12l-243 50z" fill="#8f3d3e" />
        <path d="m382 228 195-40 29 49-210 46z" fill="#fae7c6" />
        <path d="m394 225 24-5 13 56-26 6zm51-11 24-5 17 55-26 6zm51-10 24-5 22 53-27 6zm51-11 24-5 29 51-28 6z" fill="#b94e48" />
        <path d="m396 283 210-46v16l-210 46z" fill="#b34743" />
        <path d="m421 295 65-14v63l-65 15z" fill="#436d70" />
        <path d="m427 300 53-12v21l-53 12z" fill="#87b4ae" />
        <path d="m449 289 5-1v62l-5 1" fill="#efd3a6" />
        <path d="m514 276 47-10v72l-47 11z" fill="#784e42" />
        <circle cx="550" cy="305" r="3" fill="#f6ce76" />
        <path d="m255 225 72 25v55l-72-26z" fill="#547b78" />
        <path d="m260 230 60 21v16l-60-21z" fill="#9ac3b2" />
        <path d="m287 238 5 2v52l-5-2z" fill="#d9b88a" />
        <path d="m425 186 109-22v24l-109 23z" fill="#f9e7bd" />
        <text x="439" y="205" transform="rotate(-12 439 205)" fill="#833e39" fontFamily="sans-serif" fontSize="17" fontWeight="900" letterSpacing="2">BAKERY</text>
        <path d="m562 354 52-12 23 10-52 13z" fill="#c08957" />
        <path d="m562 354 23 11v20l-23-10z" fill="#855b3e" /><path d="m585 365 52-13v21l-52 12z" fill="#a6754d" />
        <ellipse cx="595" cy="346" rx="17" ry="8" transform="rotate(-14 595 346)" fill="#edbd75" />
        <path d="m589 341 2 8m5-11 2 8m5-10 2 8" stroke="#b97d45" strokeWidth="3" />
        <path d="m173 318 34 12v27l-34-12z" fill="#a56349" /><path d="m207 330 26-8v27l-26 8z" fill="#864b3c" />
        <circle cx="205" cy="298" r="30" fill="#416d57" /><circle cx="190" cy="283" r="20" fill="#4f8367" />
      </> : <>
        <path d="m215 288 65-19 58 23-65 20z" fill="#f3cb73" /><path d="m215 288 58 24v64l-58-24z" fill="#d79454" /><path d="m273 312 65-20v64l-65 20z" fill="#edb65f" />
        <path d="m336 260 74-22 67 26-74 24z" fill="#95c2b4" /><path d="m336 260 67 28v91l-67-27z" fill="#488c83" /><path d="m403 288 74-24v91l-74 24z" fill="#70a59a" />
        <path d="m452 189 74-22 67 28-74 24z" fill="#a9bdd6" /><path d="m452 189 67 30v130l-67-27z" fill="#537cab" /><path d="m519 219 74-24v130l-74 24z" fill="#7296be" />
        <path d="m349 182 37-13 38 15-38 13z" fill="#e8a39a" /><path d="m349 182 37 15v41l-37-14z" fill="#b65860" /><path d="m386 197 38-13v41l-38 13z" fill="#d67e82" />
        <circle cx="530" cy="129" r="37" fill="#f1cb77" /><path d="M500 147a37 37 0 0 0 64-33" stroke="#c99654" strokeWidth="9" />
        <path d="m565 390 43-77 44 59-43 25z" fill="#ca736b" /><path d="m608 313 1 84 43-25z" fill="#e8a194" />
        <path d="m172 244 43-50 43 50-43 15z" fill="#c7afcc" />
      </>}
      <g transform={bakery ? 'translate(332 324)' : 'translate(325 348)'}>
        <ellipse cx="14" cy="81" rx="31" ry="10" fill="#24443e" opacity=".2" />
        <path d="M-2 58H12V83H-2zM19 57H33V80H19z" fill="#394c62" />
        <path d="M-4 19H33V62H-4z" fill={bakery ? '#e8dfc3' : '#c56955'} /><path d="m33 19 8 4v37l-8 2z" fill={bakery ? '#b1b59f' : '#9e4e46'} />
        <rect x="-17" y="22" width="11" height="32" rx="3" fill="#f1c97e" /><rect x="37" y="26" width="11" height="32" rx="3" fill="#f1c97e" />
        <rect x="0" y="-12" width="32" height="30" rx="5" fill="#f1c97e" /><path d="m32-10 7 4v24l-7-1z" fill="#d4ab65" />
        <circle cx="10" cy="0" r="2" fill="#3d4244" /><circle cx="23" cy="0" r="2" fill="#3d4244" /><path d="M11 9q6 5 11 0" stroke="#3d4244" strokeWidth="2" strokeLinecap="round" />
        {bakery && <><rect x="-3" y="-22" width="38" height="13" rx="3" fill="#fbf1dc" /><circle cx="5" cy="-24" r="9" fill="#fbf1dc" /><circle cx="17" cy="-29" r="10" fill="#fbf1dc" /><circle cx="29" cy="-24" r="9" fill="#fbf1dc" /><path d="M4 21v13h23V21M4 34v21h23V34" fill="#7e9e90" /></>}
      </g>
      <path d="M80 112h65m-40-15h70M610 130h90m-64-17h43" stroke="#f1f4dd" strokeOpacity=".55" strokeWidth="13" strokeLinecap="round" />
    </svg>
  );
}
