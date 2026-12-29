#include <ctype.h>

/* C locale classification; EOF and negative values are handled safely. */
#define CC(c) ((unsigned int)(c))

int isascii(int c) { return CC(c) <= 0x7f; }
int toascii(int c) { return (int)(CC(c) & 0x7f); }
int iscntrl(int c) { return CC(c) < 0x20 || CC(c) == 0x7f; }
int isdigit(int c) { return CC(c) >= '0' && CC(c) <= '9'; }
int islower(int c) { return CC(c) >= 'a' && CC(c) <= 'z'; }
int isupper(int c) { return CC(c) >= 'A' && CC(c) <= 'Z'; }
int isalpha(int c) { return islower(c) || isupper(c); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int isblank(int c) { return CC(c) == ' ' || CC(c) == '\t'; }
int isgraph(int c) { return CC(c) > 0x20 && CC(c) < 0x7f; }
int isprint(int c) { return CC(c) >= 0x20 && CC(c) < 0x7f; }
int ispunct(int c) { return isgraph(c) && !isalnum(c); }
int isspace(int c)
{
	return CC(c) == ' ' || CC(c) == '\t' || CC(c) == '\n' ||
	    CC(c) == '\v' || CC(c) == '\f' || CC(c) == '\r';
}
int isxdigit(int c)
{
	return isdigit(c) || (CC(c) >= 'a' && CC(c) <= 'f') ||
	    (CC(c) >= 'A' && CC(c) <= 'F');
}
int tolower(int c)
{
	return isupper(c) ? c + ('a' - 'A') : c;
}
int toupper(int c)
{
	return islower(c) ? c - ('a' - 'A') : c;
}
