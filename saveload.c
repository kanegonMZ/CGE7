/*=====================================================================
	save/load files
 ======================================================================*/
#include <windows.h>
#include <ctype.h>
#include <string.h>
#include "CGE7.h"

extern int TATE;
extern int chr[1000];
extern int atr[1000];
extern int floaterchr[1000];
extern int floateratr[1000];

int RecentFileIndex[9] = { -1,-1, -1, -1, -1, -1, -1, -1, -1 };
char RecentFiles[9][MAX_PATH];

/*----------------------------------------------------------------------
	CGEdit format
 ----------------------------------------------------------------------*/
void save_CGEdit(HANDLE hFile) {
	char buf[520];
	long l, w;
	int i;

	l = 0;

	/* CGROM index */
	for (i=0; i<1000; i++) {
	    l += wsprintf(&buf[l], "%d,", chr[i]+((atr[i] & 0x80)<<1)+((atr[i] & 0x08)<<6));
	    if (l > 512) {
		WriteFile(hFile, buf, l, &w, NULL);
		l = 0;
	    }
	}
	/* fore color */
	for (i=0; i<1000; i++) {
	    l += wsprintf(&buf[l], "%d,", ((atr[i] & 0x70)>>4));
	    if (l > 512) {
		WriteFile(hFile, buf, l, &w, NULL);
		l = 0;
	    }
	}
	/* background color */
	for (i=0; i<999; i++) {
	    l += wsprintf(&buf[l], "%d,", (atr[i] & 0x07));
	    if (l > 512) {
		WriteFile(hFile, buf, l, &w, NULL);
		l = 0;
	    }
	}
	l += wsprintf(&buf[l], "%d", (atr[i] & 0x07));
	WriteFile(hFile, buf, l, &w, NULL);
}

int load_CGEdit(char *buf) {
	int i, j;
	char c;

	/* CGROM index */
	for (i=0; i<1000; i++) {
	    j = 0;
	    while ( (c=*buf++) && c >= '0' && c <= '9') j = j * 10 + (int)(c - '0');
	    atr[i] = ((j & 0x0100) >> 1) + ((j & 0x0200) >> 6);
	    chr[i] = (j & 0x00ff);
	    if (!c || c != ',') return 0;
	}
	/* fore color */
	for (i=0; i<1000; i++) {
	    j = 0;
	    while ( (c=*buf++) && c >= '0' && c <= '9') j = j * 10 + (int)(c - '0');
	    atr[i] |= j << 4;
	    if (!c || c != ',') return 0;
	}
	/* background color */
	for (i=0; i<1000; i++) {
	    j = 0;
	    while ( (c=*buf++) && c >= '0' && c <= '9') j = j * 10 + (int)(c - '0');
	    atr[i] |= j;
	    if (i < 999 & (!c || c != ',')) return 0;
	}
	return 1;
}

/*----------------------------------------------------------------------
	clipboard
 ----------------------------------------------------------------------*/
static void copy_text(HWND hwnd, const int *codes, const int *attributes,
		      int x, int y, int w, int h, int mode) {
	const int *plane;
	HGLOBAL memory;
	char *text, *p;
	int defb, grouped, columns, count, lines, length, section, i, index;

	if (w < 1 || w > 40 || h < 1 || h > 25 ||
	    x < 0 || x + w > 40 || y < 0 || y + h > 25) return;

	defb = mode != COPY_TEXT_LEGACY;
	grouped = mode == COPY_TEXT_DEFB_GROUPED;
	count = w*h;
	columns = 16;
	if (mode == COPY_TEXT_DEFB_WIDTH) columns = w;
	if (mode == COPY_TEXT_DEFB_COUNT || grouped) columns = textCopyBytes;
	if (grouped && columns > 0) {
	    columns -= columns % w;
	    if (columns == 0) return;
	}
	if (columns <= 0 || columns > count) columns = count;
	lines = (count + columns - 1) / columns;
	length = 16 + 2*(defb ? 4*count + 7*lines : 3*count);
	if (grouped) length += 2*(h - 1);
	memory = GlobalAlloc(GHND, length);
	if (!memory) return;
	text = (char *)GlobalLock(memory);
	if (!text) {
	    GlobalFree(memory);
	    return;
	}

	p = text + (defb ? wsprintf(text, "\tDEFB\t%d,%d\r\n", w, h)
			 : wsprintf(text, "%2d %2d\n", w, h));
	for (section = 0; section < 2; section++) {
	    plane = section == 0 ? codes : attributes;
	    for (i = 0; i < count; i++) {
		if (defb && i % columns == 0) p += wsprintf(p, "\tDEFB\t");
		index = (y + i/w)*40 + x + i%w;
		p += wsprintf(p, defb ? "$%02X" : "%02X", plane[index] & 0xff);
		if ((i + 1) % columns == 0 || i + 1 == count) {
		    if (defb) *p++ = '\r';
		    *p++ = '\n';
		} else {
		    *p++ = defb ? ',' : ' ';
		    if (grouped && (i + 1) % w == 0) *p++ = ' ';
		}
	    }
	}
	*p = '\0';
	GlobalUnlock(memory);
	if (!OpenClipboard(hwnd)) {
	    GlobalFree(memory);
	    return;
	}
	EmptyClipboard();
	if (!SetClipboardData(CF_TEXT, memory)) GlobalFree(memory);
	CloseClipboard();
}

void send_to_clipboard(HWND hwnd, int x1, int y1, int x2, int y2, int mode) {
	copy_text(hwnd, chr, atr, x1, y1, x2-x1+1, y2-y1+1, mode);
}

void floater_to_clipboard(HWND hwnd, int w, int h, int mode) {
	copy_text(hwnd, floaterchr, floateratr, 0, 0, w, h, mode);
}

static const char *skip_legacy_separator(const char *p) {
	while (*p && !isalnum((unsigned char)*p)) p++;
	return p;
}

static const char *skip_horizontal_space(const char *p) {
	while (*p == ' ' || *p == '\t') p++;
	return p;
}

static const char *read_number(const char *p, int base, int max, int *value) {
	const char *start = p;
	int digit, number = 0;

	while (*p) {
	    if (*p >= '0' && *p <= '9') digit = *p - '0';
	    else if (base == 16 && isxdigit((unsigned char)*p))
		digit = toupper((unsigned char)*p) - 'A' + 10;
	    else break;
	    number = number*base + digit;
	    if (number > max) return NULL;
	    p++;
	}
	if (p == start) return NULL;
	*value = number;
	return p;
}

static const char *skip_defb(const char *p) {
	static const char directive[] = "DEFB";
	int i;

	p = skip_horizontal_space(p);
	for (i = 0; directive[i]; i++, p++) {
	    if (toupper((unsigned char)*p) != directive[i]) return NULL;
	}
	if (*p != ' ' && *p != '\t') return NULL;
	return skip_horizontal_space(p);
}

static const char *finish_defb_line(const char *p) {
	p = skip_horizontal_space(p);
	if (*p == ';') {
	    while (*p && *p != '\r' && *p != '\n') p++;
	}
	if (*p && *p != '\r' && *p != '\n') return NULL;
	while (isspace((unsigned char)*p)) p++;
	return p;
}

static int read_defb(const char *p, int *width, int *height, unsigned char *data) {
	const char *start;
	int section, count, i, value;

	p = read_number(p, 10, 40, width);
	if (!p || !*width) return 0;
	p = skip_horizontal_space(p);
	if (*p++ != ',') return 0;
	p = read_number(skip_horizontal_space(p), 10, 25, height);
	if (!p || !*height) return 0;
	p = finish_defb_line(p);
	count = *width * *height;

	for (section = 0; section < 2; section++) {
	    i = 0;
	    while (i < count) {
		if (!p || !(p = skip_defb(p))) return 0;
		for (;;) {
		    if (*p++ != '$') return 0;
		    start = p;
		    p = read_number(p, 16, 255, &value);
		    if (!p || p - start != 2) return 0;
		    if (data) data[section*count + i] = (unsigned char)value;
		    i++;
		    p = skip_horizontal_space(p);
		    if (*p != ',') break;
		    if (i == count) return 0;
		    p = skip_horizontal_space(p + 1);
		}
		p = finish_defb_line(p);
	    }
	}
	return p && !*p;
}

static int read_legacy(const char *p, int *width, int *height, unsigned char *data) {
	int count, i, value;

	p = read_number(skip_legacy_separator(p), 10, 40, width);
	if (!p || !*width) return 0;
	p = read_number(skip_legacy_separator(p), 10, 25, height);
	if (!p || !*height) return 0;
	count = *width * *height * 2;
	for (i = 0; i < count; i++) {
	    p = read_number(skip_legacy_separator(p), 16, 255, &value);
	    if (!p || isalnum((unsigned char)*p)) return 0;
	    if (data) data[i] = (unsigned char)value;
	}
	return 1;
}

int receive_from_clipboard(HWND hwnd, int *width, int *height, unsigned char *data) {
	HGLOBAL memory;
	const char *text, *defb;
	int result = 0;

	if (!IsClipboardFormatAvailable(CF_TEXT) || !OpenClipboard(hwnd)) return 0;
	memory = GetClipboardData(CF_TEXT);
	if (memory && (text = (const char *)GlobalLock(memory)) != NULL) {
	    if (memchr(text, '\0', GlobalSize(memory))) {
		while (isspace((unsigned char)*text)) text++;
		defb = skip_defb(text);
		result = defb ? read_defb(defb, width, height, data)
			      : read_legacy(text, width, height, data);
	    }
	    GlobalUnlock(memory);
	}
	CloseClipboard();
	return result;
}

int check_clipboard(HWND hwnd) {
	int width, height;
	return receive_from_clipboard(hwnd, &width, &height, NULL);
}

void send_bitmap_to_clipboard(HWND hwnd, HDC hdc, int w, int h) {
	HDC hdc_mem, hdcwin;
	HBITMAP hBitmap;

	hdcwin = GetDC(hwnd);
	hdc_mem = CreateCompatibleDC(hdcwin);
	hBitmap = CreateCompatibleBitmap(hdcwin, w, h);
	if(hBitmap) {
	    SelectObject(hdc_mem, hBitmap);
	    BitBlt(hdc_mem, 0, 0, w, h, hdc, FLOATERX, FLOATERY, SRCCOPY);
	    OpenClipboard(hwnd);
	    EmptyClipboard();
	    SetClipboardData(CF_BITMAP, hBitmap);
	    CloseClipboard();
	}
	DeleteDC(hdc_mem);
	ReleaseDC(hwnd, hdcwin);
}

/*----------------------------------------------------------------------
	custom palette
 ----------------------------------------------------------------------*/
void save_palette(HANDLE hFile) {
	char buf[520];
	long l, w;
	int i, j, k;

	l = 0;

	for (i=0; i<8; i++) {
	    for (j=0; j<16; j++) {
		k = i*40 + j;
		l = wsprintf(buf, "0x%06x|CPAL_PRCOLOR,%s",
			    chr[k]+((atr[k] & 0x80)<<1)+((atr[k] & 0x77)<<16),
			    (j == 15) ? "\n" : " ");
		WriteFile(hFile, buf, l, &w, NULL);
	    }
	}
	for (i=8; i<22; i++) {
	    for (j=0; j<16; j++) {
		k = i*40 + j;
		l = wsprintf(buf, "0x%03x%s,%s", chr[k]+((atr[k] & 0x80)<<1),
			    (((atr[k] & 0x70)>>4) > (atr[k] & 0x07)) ? "" : "|CPAL_REVERSE",
			    (j == 15) ? "\n" : " ");
		WriteFile(hFile, buf, l, &w, NULL);
	    }
	}
}

/*----------------------------------------------------------------------
	Load BMP file
 ----------------------------------------------------------------------*/
LPBITMAPINFO loadBMPfile(char *fn) {
	HANDLE fh;
	BITMAPFILEHEADER header;
	LPBITMAPINFOHEADER lpInfo;
	LPBYTE lpBuf = NULL;
	DWORD size, dummy;

	fh = CreateFile(fn, GENERIC_READ, 0, NULL, OPEN_EXISTING,
			FILE_ATTRIBUTE_NORMAL, NULL);
	if (fh == INVALID_HANDLE_VALUE) {
//	    errmsg = "ファイルが開けません";
	    return NULL;
	}
	ReadFile(fh, &header, sizeof(BITMAPFILEHEADER), &dummy, NULL);
	if (header.bfType != 'BM') goto xit;
	size = GetFileSize(fh, NULL) - sizeof(BITMAPFILEHEADER);
	lpBuf = GlobalAlloc(GPTR, size);
	ReadFile(fh, lpBuf, size, &dummy, NULL);

	lpInfo = (LPBITMAPINFOHEADER)(lpBuf);
	if (lpInfo->biSize != sizeof(BITMAPINFOHEADER) ||
	    lpInfo->biPlanes != 1 ||
	    lpInfo->biHeight < 0 ||
	    lpInfo->biCompression != BI_RGB) {
//		errmsg = "サポートしていないBMPファイルです";
		goto xit;
	}
//	if (lpInfo->biBitCount != 8) {
//		errmsg = "256色BMPファイルではありません";
//		goto xit;
//	}
	if (lpInfo->biBitCount == 8 && lpInfo->biClrUsed == 0) {
	    lpInfo->biClrUsed =
		(header.bfOffBits - sizeof(BITMAPFILEHEADER) - sizeof(BITMAPINFOHEADER)) / 4;
	}
xit:
	CloseHandle(fh);
	return (LPBITMAPINFO)lpBuf;
}

/*----------------------------------------------------------------------
	Recent Used Files
 ----------------------------------------------------------------------*/
int add_recent_file(char *fn) {
	int i, j, k;
	if (fn == NULL || fn[0] == 0) return 0;
	for (i=0; i<9; i++) {
	    if (!strcmpi(&RecentFiles[i][0], fn)) {
		// すでにリスト中にあるファイルを先頭にする
		for (j=0; j<9; j++) {
		    if (RecentFileIndex[j] == i) {
			for (k=j; k>0; k--) RecentFileIndex[k] = RecentFileIndex[k-1];
			RecentFileIndex[0] = i;
			return 1;
		    }
		}
		return 0;
	    }
	}
	// リストの先頭にファイル名を追加する
	j = RecentFileIndex[8];
	if (j >= 0) RecentFiles[j][0] = 0; // 最後尾のファイル名を削除
	for (k=8; k>0; k--) RecentFileIndex[k] = RecentFileIndex[k-1];
	// 空きエントリを探す
	for (i=0; i<9; i++) {
	    if (RecentFiles[i][0] == 0) {
		strcpy(&RecentFiles[i][0], fn);
		RecentFileIndex[0] = i;
		return 1;
	    }
	}
	return 0;
}

int del_recent_file(char *fn) {
	int i, j, k;
	if (fn == NULL || fn[0] == 0) return 0;
	for (i=0; i<9; i++) {
	    if (!strcmpi(&RecentFiles[i][0], fn)) {
		// リスト中にあるファイル名を削除する
		RecentFiles[i][0] = 0;
		for (j=0; j<9; j++) {
		    if (RecentFileIndex[j] == i) {
			for (k=j; k<9-1; k++) {
			    RecentFileIndex[k] = RecentFileIndex[k+1];
			}
			RecentFileIndex[8] = -1;
			return 1;
		    }
		}
	    }
	}
	return 0;
}

char *get_recent_file(int i) {
	int j;
	if (i < 0 || i >= 9) return NULL;
	j = RecentFileIndex[i];
	if (j < 0) return NULL;
	return &RecentFiles[j][0];
}
