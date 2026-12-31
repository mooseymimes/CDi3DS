// Unpacks deflated data, for packed discs. No 3DS calls.
typedef struct { const u8 *p, *end; u32 bits; int n; bool bad; } Bits;
static u32 take(Bits* b, int n) { while (b->n < n) { if (b->p < b->end) b->bits |= (u32)*b->p++<<b->n; else if (b->n < 0) b->bad = true; b->n += 8; if (b->p >= b->end && b->n > 64) { b->bad = true; break; } } const u32 v = b->bits&((1u<<n)-1); b->bits >>= n; b->n -= n; return v; }
typedef struct { u16 count[16], sym[288], fast[512]; } Codes; // fast: what the next 9 bits begin with, if that is a code of at most 9 bits: symbol<<4|length, else 0
static void codes(Codes* c, const u8* len, int n) { u16 at[16]; memset(c->count, 0, sizeof c->count); for (int i = 0; i < n; i++) c->count[len[i]]++; c->count[0] = 0; at[1] = 0; for (int i = 1; i < 15; i++) at[i+1] = at[i]+c->count[i]; for (int i = 0; i < n; i++) if (len[i]) c->sym[at[len[i]]++] = i;
	memset(c->fast, 0, sizeof c->fast); for (int l = 1, first = 0, s = 0; l < 10; first = (first+c->count[l])<<1, s += c->count[l++]) for (int j = 0; j < c->count[l]; j++) { u32 r = 0; for (int k = 0; k < l; k++) r |= ((first+j)>>k&1)<<(l-1-k); for (; r < 512; r += 1u<<l) c->fast[r] = c->sym[s+j]<<4|l; } }
static int code(Bits* b, const Codes* c) { while (b->n < 15 && b->p < b->end) { b->bits |= (u32)*b->p++<<b->n; b->n += 8; } const u32 q = c->fast[b->bits&511]; if (q && (int)(q&15) <= b->n) { b->bits >>= q&15; b->n -= q&15; return q>>4; } int v = 0, first = 0, at = 0; for (int l = 1; l < 16; l++) { v |= take(b, 1); const int k = c->count[l]; if (v-k < first) return c->sym[at+v-first]; at += k; first = (first+k)<<1; v <<= 1; } b->bad = true; return 256; }
static bool inflate(const u8* in, u32 size, u8* out, u32 want) { // true: exactly that many bytes came out
	static const u16 base[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 }, dist[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
	static const u8 more[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 }, order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
	static Codes l, d; u8 len[320]; Bits b = { in, in+size, 0, 0, false }; u32 n = 0; bool last;
	do { last = take(&b, 1); const u32 kind = take(&b, 2); if (kind == 3 || b.bad) return false;
		if (!kind) { b.p -= b.n/8; b.bits = 0; b.n = 0; if (b.end-b.p < 4) return false; const u32 k = b.p[0]|b.p[1]<<8; b.p += 4; if (k > (u32)(b.end-b.p) || n+k > want) return false; memmove(out+n, b.p, k); n += k; b.p += k; continue; }
		if (kind == 1) { memset(len, 8, 144); memset(len+144, 9, 112); memset(len+256, 7, 24); memset(len+280, 8, 8); codes(&l, len, 288); memset(len, 5, 30); codes(&d, len, 30); }
		else { const int nl = take(&b, 5)+257, nd = take(&b, 5)+1, nc = take(&b, 4)+4; memset(len, 0, 19); for (int i = 0; i < nc; i++) len[order[i]] = take(&b, 3); codes(&l, len, 19); if (nl > 286 || nd > 30) return false;
			for (int i = 0; i < nl+nd; ) { const int s = code(&b, &l); if (b.bad || s > 18) return false; if (s < 16) { len[i++] = s; continue; } if (s == 16 && !i) return false; const u8 v = s == 16 ? len[i-1] : 0; int k = s == 16 ? 3+take(&b, 2) : s == 17 ? 3+take(&b, 3) : 11+take(&b, 7); if (i+k > nl+nd) return false; while (k--) len[i++] = v; }
			u8 dl[30]; memcpy(dl, len+nl, nd); codes(&l, len, nl); codes(&d, dl, nd); }
		for (;;) { const int s = code(&b, &l); if (b.bad) return false; if (s < 256) { if (n >= want) return false; out[n++] = s; continue; } if (s == 256) break; if (s > 285) return false; u32 k = base[s-257]+take(&b, more[s-257]); const int q = code(&b, &d); if (b.bad || q > 29) return false; const u32 back = dist[q]+take(&b, q < 2 ? 0 : q/2-1); if (back > n || n+k > want) return false; while (k--) { out[n] = out[n-back]; n++; } }
	} while (!last); return n == want; }
static u32 crc32of(const u8* p, u32 n) { static u32 t[256]; if (!t[1]) for (u32 i = 0; i < 256; i++) { u32 v = i; for (int k = 0; k < 8; k++) v = v>>1^(v&1 ? 0xEDB88320u : 0); t[i] = v; } u32 v = ~0u; while (n--) v = v>>8^t[(v^*p++)&255]; return ~v; }
#define LE16(p) ((u32)((p)[0]|(p)[1]<<8))
#define LE32(p) (LE16(p)|LE16((p)+2)<<16)
