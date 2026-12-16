/* Proves that the incremental quotient/remainder in render_planet_line gives the same landscape index as
 * the original per-pixel divide, over millions of random lines (including negative starting values). */
#include <stdio.h>
#include <stdlib.h>
static long bad, lines, px;
static void one(int x, int y, int radius, int vx, int vy, int sxlen)
{
	int div = radius << 10;
	int rx = -x * vx - y * vy + (radius << 16);
	int ry = -x * vy + y * vx + (radius << 16);
	int qx = rx / div, rrx = rx % div, qy = ry / div, rry = ry % div;
	int qvx = vx / div, rvx = vx % div, qvy = vy / div, rvy = vy % div;
	int i, ox = rx, oy = ry;
	for (i = 0; i < sxlen; i++) {
		if (qx != ox / div || qy != oy / div) { if (bad < 5) printf("MISMATCH x=%d y=%d r=%d vx=%d vy=%d i=%d: got %d,%d want %d,%d\n", x, y, radius, vx, vy, i, qx, qy, ox / div, oy / div); bad++; return; }
		px++;
		qx += qvx; rrx += rvx;
		if (rrx >= div) { rrx -= div; qx++; } else if (rrx <= -div) { rrx += div; qx--; }
		if (qx > 0 && rrx < 0) { qx--; rrx += div; } else if (qx < 0 && rrx > 0) { qx++; rrx -= div; }
		qy += qvy; rry += rvy;
		if (rry >= div) { rry -= div; qy++; } else if (rry <= -div) { rry += div; qy--; }
		if (qy > 0 && rry < 0) { qy--; rry += div; } else if (qy < 0 && rry > 0) { qy++; rry -= div; }
		ox += vx; oy += vy;
	}
	lines++;
}
int main(void)
{
	long n;
	srand(1);
	for (n = 0; n < 3000000; n++) {
		int radius = 1 + rand() % 400;
		int x = rand() % (radius + 1);
		int y = (rand() % (2 * radius + 1)) - radius;
		/* vx, vy are cos/sin of the planet rotation in 16.16: |v| <= 65536, and v = (int)(rotmat * 65536) */
		int vx = (rand() % 131073) - 65536;
		int vy = (rand() % 131073) - 65536;
		one(x, y, radius, vx, vy, 2 * x + 1);
	}
	printf("%ld lines, %ld pixels, %ld mismatches\n", lines, px, bad);
	return bad != 0;
}
