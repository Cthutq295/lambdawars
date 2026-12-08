// CRT compatibility for linking VS2013-era static libs into a VS2015+ binary.
// Provides symbols removed from the Universal CRT.
// The whole file is empty on VS2013: corecrt_io.h does not exist there.

#if defined(_MSC_VER) && (_MSC_VER >= 1900)

#include <corecrt_io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma comment(lib, "legacy_stdio_definitions.lib")

// UCRT headers turn these into macros (*__p__xxx()). Define the legacy
// data symbols the old .libs import after undefining those macros.
#pragma push_macro("_daylight")
#pragma push_macro("_timezone")
#pragma push_macro("_tzname")
#pragma push_macro("_wenviron")
#undef _daylight
#undef _timezone
#undef _tzname
#undef _wenviron

extern "C" {

// VS2013 objs use (&__iob_func()[n]) with sizeof(FILE)==48 on x86.
enum { kLegacyFileSize = 48 };

static unsigned char g_legacy_iob[3 * kLegacyFileSize];
static int g_legacy_iob_ready = 0;

static void init_legacy_iob()
{
	if ( g_legacy_iob_ready )
		return;
	memset( g_legacy_iob, 0, sizeof( g_legacy_iob ) );
	for ( int i = 0; i < 3; ++i )
	{
		*reinterpret_cast<FILE **>( g_legacy_iob + i * kLegacyFileSize ) = __acrt_iob_func( i );
	}
	g_legacy_iob_ready = 1;
}

FILE * __cdecl __iob_func( void )
{
	init_legacy_iob();
	return reinterpret_cast<FILE *>( g_legacy_iob );
}

int _daylight = 0;
long _timezone = 0;
char *_tzname[2] = { const_cast<char *>( "GMT" ), const_cast<char *>( "GMT" ) };

wchar_t *_wenviron = NULL;

} // extern "C"

namespace std
{
	const char* __cdecl _Winerror_map( int )
	{
		return "unknown error";
	}
}

#pragma pop_macro("_wenviron")
#pragma pop_macro("_tzname")
#pragma pop_macro("_timezone")
#pragma pop_macro("_daylight")

#endif // _MSC_VER >= 1900
