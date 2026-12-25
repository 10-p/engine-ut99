/*=============================================================================
	UnMisc.cpp: Various core platform-independent functions.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

// Core includes.
#include "CorePrivate.h"
#ifdef __EMSCRIPTEN__
#include "ue_pkgguid_abi.h"	// a package's GUID from the page's manifest (appPackageFileGuid)
#endif

/*-----------------------------------------------------------------------------
	FOutputDevice implementation.
-----------------------------------------------------------------------------*/

//
// Whether the ini file silences a kind of message. Errors are always reported.
//
static UBOOL IsSilenced( const FOutputDevice* Out, EName Event )
{
	return FName::SafeSuppressed(Event) && Event!=NAME_Critical && Out!=GError;
}
void FOutputDevice::Log( EName Event, const TCHAR* Str )
{
	if( !IsSilenced(this,Event) )
		Serialize( Str, Event );
}
void FOutputDevice::Log( const TCHAR* Str )
{
	if( !IsSilenced(this,NAME_Log) )
		Serialize( Str, NAME_Log );
}
void FOutputDevice::Log( const FString& S )
{
	if( !IsSilenced(this,NAME_Log) )
		Serialize( *S, NAME_Log );
}
void FOutputDevice::Log( enum EName Type, const FString& S )
{
	if( !IsSilenced(this,Type) )
		Serialize( *S, Type );
}
// Formats a log line and serializes it whole: in a stack buffer when it fits, else in a heap buffer grown until it
// does. A C library's vsnprintf returns the length it needed, or -1 when the text was cut.
static void SerializeLogf( FOutputDevice* Out, EName Event, const TCHAR* Fmt, va_list Args )
{
	TCHAR TempStr[4096];
	TCHAR* Text = TempStr;
	INT Size = ARRAY_COUNT(TempStr);
	for( ;; )
	{
		va_list ArgsCopy;
		va_copy( ArgsCopy, Args );
		INT Len = vsnprintf( Text, Size, Fmt, ArgsCopy );
		va_end( ArgsCopy );
		Text[Size-1] = 0;
		if( (Len>=0 && Len<Size) || Size>=(1<<24) )
			break;
		Size = Max( Len+1, Size*2 );
		if( Text != TempStr )
			appFree( Text );
		Text = (TCHAR*)appMalloc( Size*sizeof(TCHAR), TEXT("Logf") );
	}
	Out->Serialize( Text, Event );
	if( Text != TempStr )
		appFree( Text );
}
void FOutputDevice::Logf( EName Event, const TCHAR* Fmt, ... )
{
	if( !IsSilenced(this,Event) )
	{
		va_list Args;
		va_start( Args, Fmt );
		SerializeLogf( this, Event, Fmt, Args );
		va_end( Args );
	}
}
void FOutputDevice::Logf( const TCHAR* Fmt, ... )
{
	if( !IsSilenced(this,NAME_Log) )
	{
		va_list Args;
		va_start( Args, Fmt );
		SerializeLogf( this, NAME_Log, Fmt, Args );
		va_end( Args );
	}
}

/*-----------------------------------------------------------------------------
	FArray implementation.
-----------------------------------------------------------------------------*/

void FArray::Realloc( INT ElementSize )
{
	guard(FArray::Realloc);
	if( ArrayMax<ArrayNum || (SQWORD)ArrayMax*ElementSize>MAXINT )
		appErrorf( TEXT("Array of %i elements of %i bytes"), Max(ArrayMax,ArrayNum), ElementSize );
	INT TotalSize = ArrayMax * ElementSize;
	Data = appRealloc( Data, TotalSize, TEXT("FArray") );
	unguardf(( TEXT("%i*%i"), ArrayMax, ElementSize ));
}

void FArray::Remove( INT Index, INT Count, INT ElementSize )
{
	guardSlow(FArray::Remove);
	if( Count )
	{
		appMemmove
		(
			(BYTE*)Data + (Index      ) * ElementSize,
			(BYTE*)Data + (Index+Count) * ElementSize,
			(ArrayNum - Index - Count ) * ElementSize
		);
		ArrayNum -= Count;
		if
		(	(3*ArrayNum<2*ArrayMax || (ArrayMax-ArrayNum)*ElementSize>=16384)
		&&	(ArrayMax-ArrayNum>64 || ArrayNum==0) )
		{
			ArrayMax = ArrayNum;
			Realloc( ElementSize );
		}
	}
	checkSlow(ArrayNum>=0);
	checkSlow(ArrayMax>=ArrayNum);
	unguardSlow;
}

/*-----------------------------------------------------------------------------
	FString implementation.
-----------------------------------------------------------------------------*/

FString FString::Chr( TCHAR Ch )
{
	guardSlow(FString::Chr);
	TCHAR Temp[2]={Ch,0};
	return FString(Temp);
	unguardSlow;
}

FString FString::LeftPad( INT ChCount )
{
	guardSlow(FString::LeftPad);
	INT Pad = ChCount - Len();
	if( Pad > 0 )
	{
		TCHAR* Ch = (TCHAR*)appAlloca((Pad+1)*sizeof(TCHAR));
		INT i;
		for( i=0; i<Pad; i++ )
			Ch[i] = ' ';
		Ch[i] = 0;
		return FString(Ch) + *this;
	}
	else return *this;
	unguardSlow;
}
FString FString::RightPad( INT ChCount )
{
	guardSlow(FString::RightPad);
	INT Pad = ChCount - Len();
	if( Pad > 0 )
	{
		TCHAR* Ch = (TCHAR*)appAlloca((Pad+1)*sizeof(TCHAR));
		INT i;
		for( i=0; i<Pad; i++ )
			Ch[i] = ' ';
		Ch[i] = 0;
		return *this + (const TCHAR*)Ch;
	}
	else return *this;
	unguardSlow;
}
FString::FString( BYTE Arg, INT Digits )
: TArray<TCHAR>()
{
}
FString::FString( SBYTE Arg, INT Digits )
: TArray<TCHAR>()
{
}
FString::FString( _WORD Arg, INT Digits )
: TArray<TCHAR>()
{
}
FString::FString( SWORD Arg, INT Digits )
: TArray<TCHAR>()
{
}
FString::FString( INT Arg, INT Digits )
: TArray<TCHAR>()
{
}
FString::FString( DWORD Arg, INT Digits )
: TArray<TCHAR>()
{
}
FString::FString( FLOAT Arg, INT Digits, INT RightDigits, UBOOL LeadZero )
: TArray<TCHAR>()
{
}
FString::FString( DOUBLE Arg, INT Digits, INT RightDigits, UBOOL LeadZero )
: TArray<TCHAR>()
{
}
FString FString::Printf( const TCHAR* Fmt, ... )
{
	TCHAR TempStr[4096];
	GET_VARARGS( TempStr, ARRAY_COUNT(TempStr), Fmt );
	return FString(TempStr);
}
INT FArchive::CheckedCount( SQWORD Count, INT ElementSize )
{
	guardSlow(FArchive::CheckedCount);
	if( Count!=(INT)Count || ValidCount((INT)Count)!=Count || Count*ElementSize>MAXINT )
	{
		const INT Size=TotalSize(), Left=Size!=INDEX_NONE ? Size-Tell() : MAXINT;
		debugf( NAME_Warning, TEXT("Damaged data: %i elements of %i bytes, with %i bytes left to read"), (INT)Count, ElementSize, Left );
		SetError();
		Count = 0;
	}
	return (INT)Count;
	unguardSlow;
}
CORE_API FArchive& operator<<( FArchive& Ar, FString& A )
{
	guard(FString<<);
	A.CountBytes( Ar );
	INT SaveNum = appIsPureAnsi(*A) ? A.Num() : -A.Num();
	Ar << AR_INDEX(SaveNum);
	if( Ar.IsLoading() )
	{
		INT Num = Abs(SaveNum);
		if( SaveNum==(INT)0x80000000 || Ar.ValidCount(Num)!=Num )
		{
			Ar.SetError();
			A.Empty();
			return Ar;
		}
		// The text grows as it is read, and ends in a zero.
		((TArray<TCHAR>&)A).Empty( Min(Num,4096) );
		if( SaveNum>=0 )
			for( INT i=0; i<Num && !Ar.IsError(); i++ )
				{ANSICHAR ACh; Ar << *(BYTE*)&ACh; A.AddItem( FromAnsi(ACh) );}
		else
			for( INT i=0; i<Num && !Ar.IsError(); i++ )
				{UNICHAR UCh; Ar << UCh; A.AddItem( FromUnicode(UCh) );}
		if( Ar.IsError() || A.Num()<=1 )
			A.Empty();
		else
			A( A.Num()-1 ) = 0;
	}
	else
	{
		if( SaveNum>=0 )
			for( INT i=0; i<A.Num(); i++ )
				{ANSICHAR ACh=ToAnsi(A(i)); Ar << *(BYTE*)&ACh;}
		else
			for( INT i=0; i<A.Num(); i++ )
				{UNICHAR UCh=ToUnicode(A(i)); Ar << UCh;}
	}
	return Ar;
	unguard;
}

/*-----------------------------------------------------------------------------
	String functions.
-----------------------------------------------------------------------------*/

//
// Returns whether the string is pure ANSI.
//
CORE_API UBOOL appIsPureAnsi( const TCHAR* Str )
{
#if UNICODE
	for( ; *Str; Str++ )
		if( *Str<0 || *Str>0xff )
			return 0;
#endif
	return 1;
}

//
// Failed assertion handler.
//warning: May be called at library startup time.
//
CORE_API void VARARGS appFailAssert( const ANSICHAR* Expr, const ANSICHAR* File, INT Line )
{
	appErrorf( TEXT("Assertion failed: %s [File:%s] [Line: %i]"), appFromAnsi(Expr), appFromAnsi(File), Line );
}

//
// Gets the extension of a file, such as "PCX".  Returns NULL if none.
// string if there's no extension.
//
CORE_API const TCHAR* appFExt( const TCHAR* fname )
{
	guard(appFExt);

	if( appStrchr(fname,':') )
		fname = appStrchr(fname,':')+1;

	while( appStrchr(fname,'/') )
		fname = appStrchr(fname,'/')+1;

	while( appStrchr(fname,'.') )
		fname = appStrchr(fname,'.')+1;

	return fname;
	unguard;
}

//
// Get a static result string.
//
CORE_API TCHAR* appStaticString1024()
{
	guard(appStaticString1024);
	static TCHAR Results[256][1024];
	static INT Count=0;
	TCHAR* Result = Results[Count++ & 255];
	*Result = 0;
	return Result;
	unguard;
}

//
// Get an ANSI static string.
//
CORE_API ANSICHAR* appAnsiStaticString1024()
{
	return (ANSICHAR*)appStaticString1024();
}

//
// Find string in string, case insensitive, requires non-alphanumeric lead-in.
//
const TCHAR* appStrfind( const TCHAR* Str, const TCHAR* Find )
{
	guard(appStrfind);	
	UBOOL Alnum  = 0;
	TCHAR f      = (*Find<'a' || *Find>'z') ? (*Find) : (*Find+'A'-'a');
	INT   Length = appStrlen(Find++)-1;
	TCHAR c      = *Str++;
	while( c )
	{
		if( c>='a' && c<='z' )
			c += 'A'-'a';
		if( !Alnum && c==f && !appStrnicmp(Str,Find,Length) )
			return Str-1;
		Alnum = (c>='A' && c<='Z') || (c>='0' && c<='9');
		c = *Str++;
	}
	return NULL;
	unguard;
}

//
// Returns a certain number of spaces.
// Only one return value is valid at a time.
//
const TCHAR* appSpc( INT Num )
{
	guard(spc);
	static TCHAR Spacing[256];
	static INT OldNum=-1;
	if( Num != OldNum )
	{
		for( OldNum=0; OldNum<Num; OldNum++ )
			Spacing[OldNum] = ' ';
		Spacing[Num] = 0;
	}
	return Spacing;
	unguard;
}


/*-----------------------------------------------------------------------------
	Memory functions.
-----------------------------------------------------------------------------*/

//
// Memory functions.
//
CORE_API void appMemswap( void* Ptr1, void* Ptr2, DWORD Size )
{
	void* Temp = appAlloca(Size);
	appMemcpy( Temp, Ptr1, Size );
	appMemcpy( Ptr1, Ptr2, Size );
	appMemcpy( Ptr2, Temp, Size );
}

/*-----------------------------------------------------------------------------
	CRC functions.
-----------------------------------------------------------------------------*/

// CRC 32 polynomial.
#define CRC32_POLY 0x04c11db7
CORE_API DWORD GCRCTable[256];

//
// CRC32 computer based on CRC32_POLY.
//
DWORD appMemCrc( const void* InData, INT Length, DWORD CRC )
{
	guardSlow(appMemCrc);
	BYTE* Data = (BYTE*)InData;
	CRC = ~CRC;
	for( INT i=0; i<Length; i++ )
		CRC = (CRC << 8) ^ GCRCTable[(CRC >> 24) ^ Data[i]];
	return ~CRC;
	unguardSlow;
}

//
// String CRC.
//
DWORD appStrCrc( const TCHAR* Data )
{
	guardSlow(appStrCrc);
	INT Length = appStrlen( Data );
	DWORD CRC = 0xFFFFFFFF;
	for( INT i=0; i<Length; i++ )
	{
		TCHAR C   = Data[i];
		INT   CL  = (C&255);
		CRC       = (CRC << 8) ^ GCRCTable[(CRC >> 24) ^ CL];;
#if UNICODE
		INT   CH  = (C>>8)&255;
		CRC       = (CRC << 8) ^ GCRCTable[(CRC >> 24) ^ CH];;
#else
		// The retail engine is a UNICODE build, so a package's stored ScriptTextCRC hashes two bytes per
		// character: hash the zero high byte of a Latin-1 character too, or `ucc make` sees every retail class
		// as changed. Script text only (FDependency / UEditorEngine::MakeScripts).
		CRC       = (CRC << 8) ^ GCRCTable[(CRC >> 24)];
#endif
	}
	return ~CRC;
	unguardSlow;
}

//
// String CRC, case insensitive.
//
DWORD appStrCrcCaps( const TCHAR* Data )
{
	guardSlow(appStrCrcCaps);
	INT Length = appStrlen( Data );
	DWORD CRC = 0xFFFFFFFF;
	for( INT i=0; i<Length; i++ )
	{
		TCHAR C   = appToUpper(Data[i]);
		INT   CL  = (C&255);
		CRC       = (CRC << 8) ^ GCRCTable[(CRC >> 24) ^ CL];
#if UNICODE
		INT   CH  = (C>>8)&255;
		CRC       = (CRC << 8) ^ GCRCTable[(CRC >> 24) ^ CH];
#endif
	}
	return ~CRC;
	unguardSlow;
}

//
// Returns smallest N such that (1<<N)>=Arg.
// Note: appCeilLogTwo(0)=0 because (1<<0)=1 >= 0.
//
static BYTE GLogs[257];
CORE_API BYTE appCeilLogTwo( DWORD Arg )
{
	if( --Arg == MAXDWORD )
		return 0;
	BYTE Shift = Arg<=0x10000 ? (Arg<=0x100?0:8) : (Arg<=0x1000000?16:24);
	return Shift + GLogs[Arg>>Shift];
}

/*-----------------------------------------------------------------------------
	MD5 functions, adapted from MD5 RFC by Brandon Reinhart
-----------------------------------------------------------------------------*/

//
// Constants for MD5 Transform.
//

enum {S11=7};
enum {S12=12};
enum {S13=17};
enum {S14=22};
enum {S21=5};
enum {S22=9};
enum {S23=14};
enum {S24=20};
enum {S31=4};
enum {S32=11};
enum {S33=16};
enum {S34=23};
enum {S41=6};
enum {S42=10};
enum {S43=15};
enum {S44=21};

static BYTE PADDING[64] = {
	0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0
};

//
// Basic MD5 transformations.
//
#define F(x, y, z) (((x) & (y)) | ((~x) & (z)))
#define G(x, y, z) (((x) & (z)) | ((y) & (~z)))
#define H(x, y, z) ((x) ^ (y) ^ (z))
#define I(x, y, z) ((y) ^ ((x) | (~z)))

//
// Rotates X left N bits.
//
#define ROTLEFT(x, n) (((x) << (n)) | ((x) >> (32-(n))))

//
// Rounds 1, 2, 3, and 4 MD5 transformations.
// Rotation is seperate from addition to prevent recomputation.
//
#define FF(a, b, c, d, x, s, ac) { \
	(a) += F ((b), (c), (d)) + (x) + (DWORD)(ac); \
	(a) = ROTLEFT ((a), (s)); \
	(a) += (b); \
}

#define GG(a, b, c, d, x, s, ac) { \
	(a) += G ((b), (c), (d)) + (x) + (DWORD)(ac); \
	(a) = ROTLEFT ((a), (s)); \
	(a) += (b); \
}

#define HH(a, b, c, d, x, s, ac) { \
	(a) += H ((b), (c), (d)) + (x) + (DWORD)(ac); \
	(a) = ROTLEFT ((a), (s)); \
	(a) += (b); \
}

#define II(a, b, c, d, x, s, ac) { \
	(a) += I ((b), (c), (d)) + (x) + (DWORD)(ac); \
	(a) = ROTLEFT ((a), (s)); \
	(a) += (b); \
}

//
// MD5 initialization.  Begins an MD5 operation, writing a new context.
//
CORE_API void appMD5Init( FMD5Context* context )
{
	context->count[0] = context->count[1] = 0;
	// Load magic initialization constants.
	context->state[0] = 0x67452301;
	context->state[1] = 0xefcdab89;
	context->state[2] = 0x98badcfe;
	context->state[3] = 0x10325476;
}

//
// MD5 block update operation.  Continues an MD5 message-digest operation,
// processing another message block, and updating the context.
//
CORE_API void appMD5Update( FMD5Context* context, BYTE* input, INT inputLen )
{
	INT i, index, partLen;

	// Compute number of bytes mod 64.
	index = (INT)((context->count[0] >> 3) & 0x3F);

	// Update number of bits.
	if ((context->count[0] += ((DWORD)inputLen << 3)) < ((DWORD)inputLen << 3))
		context->count[1]++;
	context->count[1] += ((DWORD)inputLen >> 29);

	partLen = 64 - index;

	// Transform as many times as possible.
	if (inputLen >= partLen) {
		appMemcpy( &context->buffer[index], input, partLen );
		appMD5Transform( context->state, context->buffer );
		for (i = partLen; i + 63 < inputLen; i += 64)
			appMD5Transform( context->state, &input[i] );
		index = 0;
	} else
		i = 0;

	// Buffer remaining input.
	appMemcpy( &context->buffer[index], &input[i], inputLen-i );
}

//
// MD5 finalization. Ends an MD5 message-digest operation, writing the
// the message digest and zeroizing the context.
// Digest is 16 BYTEs.
//
CORE_API void appMD5Final ( BYTE* digest, FMD5Context* context )
{
	BYTE bits[8];
	INT index, padLen;

	// Save number of bits.
	appMD5Encode( bits, context->count, 8 );

	// Pad out to 56 mod 64.
	index = (INT)((context->count[0] >> 3) & 0x3f);
	padLen = (index < 56) ? (56 - index) : (120 - index);
	appMD5Update( context, PADDING, padLen );

	// Append length (before padding).
	appMD5Update( context, bits, 8 );

	// Store state in digest
	appMD5Encode( digest, context->state, 16 );

	// Zeroize sensitive information.
	appMemset( context, 0, sizeof(*context) );
}

//
// MD5 basic transformation. Transforms state based on block.
//
CORE_API void appMD5Transform( DWORD* state, BYTE* block )
{
	DWORD a = state[0], b = state[1], c = state[2], d = state[3], x[16];

	appMD5Decode( x, block, 64 );

	// Round 1
	FF (a, b, c, d, x[ 0], S11, 0xd76aa478); /* 1 */
	FF (d, a, b, c, x[ 1], S12, 0xe8c7b756); /* 2 */
	FF (c, d, a, b, x[ 2], S13, 0x242070db); /* 3 */
	FF (b, c, d, a, x[ 3], S14, 0xc1bdceee); /* 4 */
	FF (a, b, c, d, x[ 4], S11, 0xf57c0faf); /* 5 */
	FF (d, a, b, c, x[ 5], S12, 0x4787c62a); /* 6 */
	FF (c, d, a, b, x[ 6], S13, 0xa8304613); /* 7 */
	FF (b, c, d, a, x[ 7], S14, 0xfd469501); /* 8 */
	FF (a, b, c, d, x[ 8], S11, 0x698098d8); /* 9 */
	FF (d, a, b, c, x[ 9], S12, 0x8b44f7af); /* 10 */
	FF (c, d, a, b, x[10], S13, 0xffff5bb1); /* 11 */
	FF (b, c, d, a, x[11], S14, 0x895cd7be); /* 12 */
	FF (a, b, c, d, x[12], S11, 0x6b901122); /* 13 */
	FF (d, a, b, c, x[13], S12, 0xfd987193); /* 14 */
	FF (c, d, a, b, x[14], S13, 0xa679438e); /* 15 */
	FF (b, c, d, a, x[15], S14, 0x49b40821); /* 16 */

	// Round 2
	GG (a, b, c, d, x[ 1], S21, 0xf61e2562); /* 17 */
	GG (d, a, b, c, x[ 6], S22, 0xc040b340); /* 18 */
	GG (c, d, a, b, x[11], S23, 0x265e5a51); /* 19 */
	GG (b, c, d, a, x[ 0], S24, 0xe9b6c7aa); /* 20 */
	GG (a, b, c, d, x[ 5], S21, 0xd62f105d); /* 21 */
	GG (d, a, b, c, x[10], S22,  0x2441453); /* 22 */
	GG (c, d, a, b, x[15], S23, 0xd8a1e681); /* 23 */
	GG (b, c, d, a, x[ 4], S24, 0xe7d3fbc8); /* 24 */
	GG (a, b, c, d, x[ 9], S21, 0x21e1cde6); /* 25 */
	GG (d, a, b, c, x[14], S22, 0xc33707d6); /* 26 */
	GG (c, d, a, b, x[ 3], S23, 0xf4d50d87); /* 27 */
	GG (b, c, d, a, x[ 8], S24, 0x455a14ed); /* 28 */
	GG (a, b, c, d, x[13], S21, 0xa9e3e905); /* 29 */
	GG (d, a, b, c, x[ 2], S22, 0xfcefa3f8); /* 30 */
	GG (c, d, a, b, x[ 7], S23, 0x676f02d9); /* 31 */
	GG (b, c, d, a, x[12], S24, 0x8d2a4c8a); /* 32 */

	// Round 3
	HH (a, b, c, d, x[ 5], S31, 0xfffa3942); /* 33 */
	HH (d, a, b, c, x[ 8], S32, 0x8771f681); /* 34 */
	HH (c, d, a, b, x[11], S33, 0x6d9d6122); /* 35 */
	HH (b, c, d, a, x[14], S34, 0xfde5380c); /* 36 */
	HH (a, b, c, d, x[ 1], S31, 0xa4beea44); /* 37 */
	HH (d, a, b, c, x[ 4], S32, 0x4bdecfa9); /* 38 */
	HH (c, d, a, b, x[ 7], S33, 0xf6bb4b60); /* 39 */
	HH (b, c, d, a, x[10], S34, 0xbebfbc70); /* 40 */
	HH (a, b, c, d, x[13], S31, 0x289b7ec6); /* 41 */
	HH (d, a, b, c, x[ 0], S32, 0xeaa127fa); /* 42 */
	HH (c, d, a, b, x[ 3], S33, 0xd4ef3085); /* 43 */
	HH (b, c, d, a, x[ 6], S34,  0x4881d05); /* 44 */
	HH (a, b, c, d, x[ 9], S31, 0xd9d4d039); /* 45 */
	HH (d, a, b, c, x[12], S32, 0xe6db99e5); /* 46 */
	HH (c, d, a, b, x[15], S33, 0x1fa27cf8); /* 47 */
	HH (b, c, d, a, x[ 2], S34, 0xc4ac5665); /* 48 */

	// Round 4
	II (a, b, c, d, x[ 0], S41, 0xf4292244); /* 49 */
	II (d, a, b, c, x[ 7], S42, 0x432aff97); /* 50 */
	II (c, d, a, b, x[14], S43, 0xab9423a7); /* 51 */
	II (b, c, d, a, x[ 5], S44, 0xfc93a039); /* 52 */
	II (a, b, c, d, x[12], S41, 0x655b59c3); /* 53 */
	II (d, a, b, c, x[ 3], S42, 0x8f0ccc92); /* 54 */
	II (c, d, a, b, x[10], S43, 0xffeff47d); /* 55 */
	II (b, c, d, a, x[ 1], S44, 0x85845dd1); /* 56 */
	II (a, b, c, d, x[ 8], S41, 0x6fa87e4f); /* 57 */
	II (d, a, b, c, x[15], S42, 0xfe2ce6e0); /* 58 */
	II (c, d, a, b, x[ 6], S43, 0xa3014314); /* 59 */
	II (b, c, d, a, x[13], S44, 0x4e0811a1); /* 60 */
	II (a, b, c, d, x[ 4], S41, 0xf7537e82); /* 61 */
	II (d, a, b, c, x[11], S42, 0xbd3af235); /* 62 */
	II (c, d, a, b, x[ 2], S43, 0x2ad7d2bb); /* 63 */
	II (b, c, d, a, x[ 9], S44, 0xeb86d391); /* 64 */

	state[0] += a;
	state[1] += b;
	state[2] += c;
	state[3] += d;

	// Zeroize sensitive information.
	appMemset( x, 0, sizeof(x) );
}

//
// Encodes input (DWORD) into output (BYTE).
// Assumes len is a multiple of 4.
//
CORE_API void appMD5Encode( BYTE* output, DWORD* input, INT len )
{
	INT i, j;

	for (i = 0, j = 0; j < len; i++, j += 4) {
		output[j] = (BYTE)(input[i] & 0xff);
		output[j+1] = (BYTE)((input[i] >> 8) & 0xff);
		output[j+2] = (BYTE)((input[i] >> 16) & 0xff);
		output[j+3] = (BYTE)((input[i] >> 24) & 0xff);
	}
}

//
// Decodes input (BYTE) into output (DWORD).
// Assumes len is a multiple of 4.
//
CORE_API void appMD5Decode( DWORD* output, BYTE* input, INT len )
{
	INT i, j;

	for (i = 0, j = 0; j < len; i++, j += 4)
		output[i] = ((DWORD)input[j]) | (((DWORD)input[j+1]) << 8) |
		(((DWORD)input[j+2]) << 16) | (((DWORD)input[j+3]) << 24);
}

/*-----------------------------------------------------------------------------
	Exceptions.
-----------------------------------------------------------------------------*/

//
// Throw a string exception with a message.
//
CORE_API void VARARGS appThrowf( const TCHAR* Fmt, ... )
{
	// The arguments can point into the last message, when it is thrown again.
	static TCHAR TempStr[4096];
	TCHAR NewStr[4096];
	GET_VARARGS(NewStr,ARRAY_COUNT(NewStr),Fmt);
	appStrcpy( TempStr, NewStr );
	// Echo the reason to stdout first, as "[appThrowf] <reason>", so a throw that nothing catches still names
	// its cause.
	printf("[appThrowf] %s\n", TempStr);
	fflush(stdout);
	throw( TempStr );
}

/*-----------------------------------------------------------------------------
	Parameter parsing.
-----------------------------------------------------------------------------*/

//
// Get a string from a text string.
//
CORE_API UBOOL Parse
(
	const TCHAR* Stream, 
	const TCHAR* Match,
	TCHAR*		 Value,
	INT			 MaxLen
)
{
	guard(ParseString);

	const TCHAR* Found = appStrfind(Stream,Match);
	const TCHAR* Start;

	if( Found )
	{
		Start = Found + appStrlen(Match);
		if( *Start == '\x22' )
		{
			// Quoted string with spaces.
			appStrncpy( Value, Start+1, MaxLen );
			Value[MaxLen-1]=0;
			TCHAR* Temp = appStrchr( Value, '\x22' );
			if( Temp != NULL )
				*Temp=0;
		}
		else
		{
			// Non-quoted string without spaces.
			appStrncpy( Value, Start, MaxLen );
			Value[MaxLen-1]=0;
			TCHAR* Temp;
			Temp = appStrchr( Value, ' '  ); if( Temp ) *Temp=0;
			Temp = appStrchr( Value, '\r' ); if( Temp ) *Temp=0;
			Temp = appStrchr( Value, '\n' ); if( Temp ) *Temp=0;
			Temp = appStrchr( Value, '\t' ); if( Temp ) *Temp=0;
			Temp = appStrchr( Value, ','  ); if( Temp ) *Temp=0;
		}
		return 1;
	}
	else return 0;
	unguard;
}

//
// See if a command-line parameter exists in the stream.
//
UBOOL CORE_API ParseParam( const TCHAR* Stream, const TCHAR* Param )
{
	guard(GetParam);
	const TCHAR* Start = Stream;
	if( *Stream )
		while( (Start=appStrfind(Start+1,Param)) != NULL )
			if( Start>Stream && (Start[-1]=='-' || Start[-1]=='/') )
				return 1;
	return 0;
	unguard;
}

// 
// Parse a string.
//
UBOOL Parse( const TCHAR* Stream, const TCHAR* Match, FString& Value )
{
	guard(FString::Parse);
	TCHAR Temp[4096]=TEXT("");
	if( ::Parse( Stream, Match, Temp, ARRAY_COUNT(Temp) ) )
	{
		Value = Temp;
		return 1;
	}
	else return 0;
	unguard;
}

//
// Parse a quadword.
//
UBOOL Parse( const TCHAR* Stream, const TCHAR* Match, QWORD& Value )
{
	guard(ParseQWORD);
	return Parse( Stream, Match, *(SQWORD*)&Value );
	unguard;
}

//
// Parse a signed quadword.
//
UBOOL Parse( const TCHAR* Stream, const TCHAR* Match, SQWORD& Value )
{
	guard(ParseSQWORD);
	TCHAR Temp[4096]=TEXT(""), *Ptr=Temp;
	if( ::Parse( Stream, Match, Temp, ARRAY_COUNT(Temp) ) )
	{
		Value = 0;
		UBOOL Negative = (*Ptr=='-');
		Ptr += Negative;
		while( *Ptr>='0' && *Ptr<='9' )
			Value = Value*10 + *Ptr++ - '0';
		if( Negative )
			Value = -Value;
		return 1;
	}
	else return 0;
	unguard;
}

//
// Get an object from a text stream.
//
CORE_API UBOOL ParseObject( const TCHAR* Stream, const TCHAR* Match, UClass* Class, UObject*& DestRes, UObject* InParent )
{
	guard(ParseUObject);
	TCHAR TempStr[256];
	if( !Parse( Stream, Match, TempStr, NAME_SIZE ) )
	{
		return 0;
	}
	else if( appStricmp(TempStr,TEXT("NONE"))==0 )
	{
		DestRes = NULL;
		return 1;
	}
	else
	{
		// Look this object up.
		UObject* Res;
		Res = UObject::StaticFindObject( Class, InParent, TempStr );
		if( !Res )
			return 0;
		DestRes = Res;
		return 1;
	}
	unguard;
}

//
// Get a name.
//
CORE_API UBOOL Parse
(
	const TCHAR* Stream, 
	const TCHAR* Match, 
	FName& Name
)
{
	guard(ParseFName);
	TCHAR TempStr[NAME_SIZE];

	if( !Parse(Stream,Match,TempStr,NAME_SIZE) )
		return 0;
	Name = FName( TempStr );

	return 1;
	unguard;
}

//
// Get a DWORD.
//
CORE_API UBOOL Parse( const TCHAR* Stream, const TCHAR* Match, DWORD& Value )
{
	guard(ParseDWORD);

	const TCHAR* Temp = appStrfind(Stream,Match);
	TCHAR* End;
	if( Temp==NULL )
		return 0;
	Value = appStrtoi( Temp + appStrlen(Match), &End, 10 );

	return 1;
	unguard;
}

//
// Get a byte.
//
UBOOL CORE_API Parse( const TCHAR* Stream, const TCHAR* Match, BYTE& Value )
{
	guard(ParseBYTE);

	const TCHAR* Temp = appStrfind(Stream,Match);
	if( Temp==NULL )
		return 0;
	Temp += appStrlen( Match );
	Value = (BYTE)appAtoi( Temp );
	return Value!=0 || appIsDigit(Temp[0]);

	unguard;
}

//
// Get a signed byte.
//
UBOOL CORE_API Parse( const TCHAR* Stream, const TCHAR* Match, SBYTE& Value )
{
	guard(ParseCHAR);
	const TCHAR* Temp = appStrfind(Stream,Match);
	if( Temp==NULL )
		return 0;
	Temp += appStrlen( Match );
	Value = appAtoi( Temp );
	return Value!=0 || appIsDigit(Temp[0]);
	unguard;
}

//
// Get a word.
//
UBOOL CORE_API Parse( const TCHAR* Stream, const TCHAR* Match, _WORD& Value )
{
	guard(ParseWORD);
	const TCHAR* Temp = appStrfind( Stream, Match );
	if( Temp==NULL )
		return 0;
	Temp += appStrlen( Match );
	Value = (_WORD)appAtoi( Temp );
	return Value!=0 || appIsDigit(Temp[0]);
	unguard;
}

//
// Get a signed word.
//
UBOOL CORE_API Parse( const TCHAR* Stream, const TCHAR* Match, SWORD& Value )
{
	guard(ParseSWORD);
	const TCHAR* Temp = appStrfind( Stream, Match );
	if( Temp==NULL )
		return 0;
	Temp += appStrlen( Match );
	Value = (SWORD)appAtoi( Temp );
	return Value!=0 || appIsDigit(Temp[0]);
	unguard;
}

//
// Get a floating-point number.
//
UBOOL CORE_API Parse( const TCHAR* Stream, const TCHAR* Match, FLOAT& Value )
{
	guard(ParseFLOAT);
	const TCHAR* Temp = appStrfind( Stream, Match );
	if( Temp==NULL )
		return 0;
	Value = appAtof( Temp+appStrlen(Match) );
	return 1;
	unguard;
}

//
// Get a signed double word.
//
UBOOL CORE_API Parse( const TCHAR* Stream, const TCHAR* Match, INT& Value )
{
	guard(ParseINT);
	const TCHAR* Temp = appStrfind( Stream, Match );
	if( Temp==NULL )
		return 0;
	Value = appAtoi( Temp + appStrlen(Match) );
	return 1;
	unguard;
}

//
// Get a boolean value.
//
UBOOL CORE_API ParseUBOOL( const TCHAR* Stream, const TCHAR* Match, UBOOL& OnOff )
{
	guard(ParseUBOOL);
	TCHAR TempStr[16];
	if( Parse( Stream, Match, TempStr, 16 ) )
	{
		OnOff
		=	!appStricmp(TempStr,TEXT("On"))
		||	!appStricmp(TempStr,TEXT("True"))
		||	!appStricmp(TempStr,GTrue)
		||	!appStricmp(TempStr,TEXT("1"));
		return 1;
	}
	else return 0;
	unguard;
}

//
// Get a globally unique identifier.
//
CORE_API UBOOL Parse( const TCHAR* Stream, const TCHAR* Match, class FGuid& Guid )
{
	guard(ParseGUID);

	TCHAR Temp[256];
	if( !Parse( Stream, Match, Temp, ARRAY_COUNT(Temp) ) )
		return 0;

	Guid.A = Guid.B = Guid.C = Guid.D = 0;
	if( appStrlen(Temp)==32 )
	{
		TCHAR* End;
		Guid.D = appStrtoi( Temp+24, &End, 16 ); Temp[24]=0;
		Guid.C = appStrtoi( Temp+16, &End, 16 ); Temp[16]=0;
		Guid.B = appStrtoi( Temp+8,  &End, 16 ); Temp[8 ]=0;
		Guid.A = appStrtoi( Temp+0,  &End, 16 ); Temp[0 ]=0;
	}
	return 1;

	unguard;
}

//
// Sees if Stream starts with the named command.  If it does,
// skips through the command and blanks past it.  Returns 1 of match,
// 0 if not.
//
CORE_API UBOOL ParseCommand
(
	const TCHAR** Stream, 
	const TCHAR*  Match
)
{
	guard(ParseCommand);

	while( (**Stream==' ')||(**Stream==9) )
		(*Stream)++;

	if( appStrnicmp(*Stream,Match,appStrlen(Match))==0 )
	{
		*Stream += appStrlen(Match);
		if( !appIsAlnum(**Stream) )
		{
			while ((**Stream==' ')||(**Stream==9)) (*Stream)++;
			return 1; // Success.
		}
		else
		{
			*Stream -= appStrlen(Match);
			return 0; // Only found partial match.
		}
	}
	else return 0; // No match.
	unguard;
}

//
// Get next command.  Skips past comments and cr's.
//
CORE_API void ParseNext( const TCHAR** Stream )
{
	guard(ParseNext);

	// Skip over spaces, tabs, cr's, and linefeeds.
	SkipJunk:
	while( **Stream==' ' || **Stream==9 || **Stream==13 || **Stream==10 )
		++*Stream;

	if( **Stream==';' )
	{
		// Skip past comments.
		while( **Stream!=0 && **Stream!=10 && **Stream!=13 )
			++*Stream;
		goto SkipJunk;
	}

	// Upon exit, *Stream either points to valid Stream or a nul.
	unguard;
}

//
// Grab the next space-delimited string from the input stream.
// If quoted, gets entire quoted string.
//
//
// Is this command-line token a global option (Key=Value) rather than a URL? See UnFile.h.
//
CORE_API UBOOL appIsGlobalOptionToken( const TCHAR* Token )
{
	guard(appIsGlobalOptionToken);
	if( !Token || !*Token )
		return 0;
	for( const TCHAR* P=Token; *P; P++ )
	{
		if( *P == '?' )
			return 0;   // a URL's own options start here — the token is a URL
		if( *P == '=' )
			return P != Token;   // Key=Value, and Key is not empty
	}
	return 0;
	unguard;
}

//
// Apply every `-ini:<File>:[<Section>]:<Key>=<Value>` token on the command line. See UnFile.h.
//
// The launcher sets the player name this way (`-ini:User:[DefaultPlayer]:Name=<name>`), among others.
// The file part uses the config cache's own generic names, so `User` and `System` resolve to whatever
// this platform's inis actually are (FConfigCacheIni::Find translates them) — no path is hardcoded here.
// Applied straight after GConfig->Init, i.e. before any class loads its config properties.
//
CORE_API void appApplyIniOverrides()
{
	guard(appApplyIniOverrides);
	if( !GConfig )
		return;
	const TCHAR* Stream = appCmdLine();
	TCHAR Token[1024];
	while( ParseToken( Stream, Token, ARRAY_COUNT(Token), 0 ) )
	{
		if( appStrnicmp( Token, TEXT("-ini:"), 5 )!=0 )
			continue;
		// -ini:<File>:[<Section>]:<Key>=<Value>
		TCHAR* File = Token + 5;
		TCHAR* Open = appStrstr( File, TEXT(":[") );
		if( !Open )
			continue;
		TCHAR* Section = Open + 2;
		TCHAR* Close = appStrstr( Section, TEXT("]:") );
		if( !Close )
			continue;
		TCHAR* Key = Close + 2;
		TCHAR* Eq = appStrstr( Key, TEXT("=") );
		if( !Eq || Eq==Key )
			continue;
		TCHAR* Value = Eq + 1;
		*Open = 0; *Close = 0; *Eq = 0;
		if( !*File || !*Section || appIsServersSection(Section) )
			continue;
		GConfig->SetString( Section, Key, Value, File );
		debugf( NAME_Init, TEXT("Ini override: [%s] %s=%s (%s)"), Section, Key, Value, File );
	}
	unguard;
}

CORE_API UBOOL ParseToken( const TCHAR*& Str, TCHAR* Result, INT MaxLen, UBOOL UseEscape )
{
	guard(ParseToken);
	INT Len=0;

	// Skip spaces and tabs.
	while( *Str==' ' || *Str==9 )
		Str++;
	if( *Str == 34 )
	{
		// Get quoted string.
		Str++;
		while( *Str && *Str!=34 && (Len+1)<MaxLen )
		{
			TCHAR c = *Str++;
			if( c=='\\' && UseEscape )
			{
				// Get escape.
				c = *Str;
				if( !c )
					break;
				Str++;
			}
			if( (Len+1)<MaxLen )
				Result[Len++] = c;
		}
		if( *Str==34 )
			Str++;
	}
	else
	{
		// Get unquoted string.
		for( ; *Str && *Str!=' ' && *Str!=9; Str++ )
			if( (Len+1)<MaxLen )
				Result[Len++] = *Str;
	}
	Result[Len]=0;
	return Len!=0;
	unguard;
}
CORE_API UBOOL ParseToken( const TCHAR*& Str, FString& Arg, UBOOL UseEscape )
{
	TCHAR Buffer[1024];
	if( ParseToken( Str, Buffer, ARRAY_COUNT(Buffer), UseEscape ) )
	{
		Arg = Buffer;
		return 1;
	}
	return 0;
}
CORE_API FString ParseToken( const TCHAR*& Str, UBOOL UseEscape )
{
	TCHAR Buffer[1024];
	if( ParseToken( Str, Buffer, ARRAY_COUNT(Buffer), UseEscape ) )
		return Buffer;
	else
		return TEXT("");
}

//
// Get a line of Stream (everything up to, but not including, CR/LF.
// Returns 0 if ok, nonzero if at end of stream and returned 0-length string.
//
CORE_API UBOOL ParseLine
(
	const TCHAR**	Stream,
	TCHAR*			Result,
	INT				MaxLen,
	UBOOL			Exact
)
{
	guard(ParseLine);
	UBOOL GotStream=0;
	UBOOL IsQuoted=0;
	UBOOL Ignore=0;

	*Result=0;
	while( **Stream!=0 && **Stream!=10 && **Stream!=13 && --MaxLen>0 )
	{
		// Start of comments.
		if( !IsQuoted && !Exact && (*Stream)[0]=='/' && (*Stream)[1]=='/' )
			Ignore = 1;
		
		// Command chaining.
		if( !IsQuoted && !Exact && **Stream=='|' )
			break;

		// Check quoting.
		IsQuoted = IsQuoted ^ (**Stream==34);
		GotStream=1;

		// Got stuff.
		if( !Ignore )
			*(Result++) = *((*Stream)++);
		else
			(*Stream)++;
	}
	if( Exact )
	{
		// Eat up exactly one CR/LF.
		if( **Stream == 13 )
			(*Stream)++;
		if( **Stream == 10 )
			(*Stream)++;
	}
	else
	{
		// Eat up all CR/LF's.
		while( **Stream==10 || **Stream==13 || **Stream=='|' )
			(*Stream)++;
	}
	*Result=0;
	return **Stream!=0 || GotStream;
	unguard;
}
CORE_API UBOOL ParseLine
(
	const TCHAR**	Stream,
	FString&		Result,
	UBOOL			Exact
)
{
	guard(ParseLine);
	TCHAR Temp[4096]=TEXT("");
	UBOOL Success = ParseLine( Stream, Temp, ARRAY_COUNT(Temp), Exact );
	Result = Temp;
	return Success;
	unguard;
}

/*----------------------------------------------------------------------------
	String substitution.
----------------------------------------------------------------------------*/

CORE_API FString appFormat( FString Src, const TMultiMap<FString,FString>& Map )
{
	guard(appFormat);
	FString Result;
	for( INT Toggle=0; ; Toggle^=1 )
	{
		INT Pos=Src.InStr(TEXT("%")), NewPos=Pos>=0 ? Pos : Src.Len();
		FString Str = Src.Left( NewPos );
		if( Toggle )
		{
			const FString* Ptr = Map.Find( Str );
			if( Ptr )
				Result += *Ptr;
			else if( NewPos!=Src.Len() )
				Result += US + TEXT("%") + Str + TEXT("%");
			else
				Result += US + TEXT("%") + Str;
		}
		else Result += Str;
		Src = Src.Mid( NewPos+1 );
		if( Pos<0 )
			break;
	}
	return Result;
	unguard;
}

//
// Replace the codes in a text, %s and the like, by the values in their order. A code without a fitting value stays.
//
CORE_API FString appFillText( const TCHAR* Text, const FTextValue* Values, INT Count )
{
	guard(appFillText);
	FString Result;
	TArray<TCHAR>& Chars = Result.GetCharArray();
	INT Used=0;
	while( *Text )
	{
		if( Text[0]!='%' || Text[1]=='%' )
		{
			Chars.AddItem( *Text );
			Text += Text[0]=='%' ? 2 : 1;
			continue;
		}

		// Flags, width and precision of at most three digits, size.
		TCHAR Code[24]=TEXT("%");
		INT   Len=1, Digits;
		const TCHAR* End = Text+1;
		while( *End && appStrchr( TEXT("-+ #0"), *End ) && Len<6 )
			Code[Len++] = *End++;
		for( Digits=0; appIsDigit(*End) && Digits<3; Digits++ )
			Code[Len++] = *End++;
		if( *End=='.' )
		{
			Code[Len++] = *End++;
			for( Digits=0; appIsDigit(*End) && Digits<3; Digits++ )
				Code[Len++] = *End++;
		}
		while( *End=='l' || *End=='h' )
			End++;
		TCHAR Kind = *End;
		const FTextValue* Value = Used<Count && Kind && appStrchr( TEXT("sSdiuxXcfFgGeE"), Kind ) ? &Values[Used++] : NULL;

		// Any value can be a text; a number is none.
		FString Part;
		UBOOL IsText = Kind=='s' || Kind=='S', IsReal = Kind && appStrchr( TEXT("fFgGeE"), Kind );
		if( Value && Value->Kind==FTextValue::VALUE_Text && IsText )
		{
			Code[Len] = 's';
			Part      = Len>1 ? FString::Printf( Code, Value->Text ) : FString( Value->Text );
		}
		else if( Value && Value->Kind!=FTextValue::VALUE_Text && (IsText || IsReal || Value->Kind==FTextValue::VALUE_Whole) )
		{
			UBOOL Real = IsText ? Value->Kind==FTextValue::VALUE_Real : IsReal;
			Code[Len]  = IsText ? (Real ? 'f' : 'i') : Kind;
			Part       = Real ? FString::Printf( Code, Value->Real ) : FString::Printf( Code, Value->Whole );
		}
		else
		{
			Chars.AddItem( *Text++ );
			continue;
		}
		for( const TCHAR* C=*Part; *C; C++ )
			Chars.AddItem( *C );
		Text = End+1;
	}
	if( Chars.Num() )
		Chars.AddItem( 0 );
	return Result;
	unguard;
}

/*----------------------------------------------------------------------------
	Localization.
----------------------------------------------------------------------------*/

//
// Packages whose .int is in a Paths folder (a conversion's own System folder) and not in the base
// directory, each with its path from the base directory, without extension; built for GIntPaths.
//
struct FIntOutsideBase
{
	FString Package;
	FString Stem;
};
static TArray<FIntOutsideBase> GIntOutsideBase;
static TArray<FString> GIntPaths;

//
// Where Package's .int is when the base directory lacks it: the path, relative to the base directory
// and without extension, in the first Paths folder that has it. NULL when the base directory has it or
// no Paths folder does.
//
CORE_API const TCHAR* appLocalizationStem( const TCHAR* Package )
{
	guard(appLocalizationStem);
	if( !GSys )
		return NULL;
	UBOOL Same = GIntPaths.Num()==GSys->Paths.Num();
	for( INT i=0; Same && i<GSys->Paths.Num(); i++ )
		Same = GIntPaths(i)==GSys->Paths(i);
	if( !Same )
	{
		GIntPaths = GSys->Paths;
		GIntOutsideBase.Empty();
		TArray<FString> Base = GFileManager->FindFiles( *(FString(appBaseDir()) + TEXT("*.int")), 1, 0 );
		for( INT i=0; i<GSys->Paths.Num(); i++ )
		{
			INT Wildcard = GSys->Paths(i).InStr( TEXT("*.") );
			if( Wildcard<0 )
				continue;
			FString Dir = GSys->Paths(i).Left( Wildcard );
			TArray<FString> Files = GFileManager->FindFiles( *(FString(appBaseDir()) + Dir + TEXT("*.int")), 1, 0 );
			for( INT j=0; j<Files.Num(); j++ )
			{
				if( Base.FindItemIndex(Files(j))!=INDEX_NONE )
					continue;
				FString Name = Files(j).Left( Files(j).Len() - 4 );
				UBOOL Known = 0;
				for( INT k=0; !Known && k<GIntOutsideBase.Num(); k++ )
					Known = GIntOutsideBase(k).Package==Name;
				if( !Known )
				{
					FIntOutsideBase& Entry = *new(GIntOutsideBase)FIntOutsideBase;
					Entry.Package = Name;
					Entry.Stem    = Dir + Name;
				}
			}
		}
		if( GIntOutsideBase.Num() )
		{
			FIntOutsideBase& First = GIntOutsideBase(0);
			debugf( NAME_Init, TEXT("Localization: %i packages read from Paths folders, %s first"), GIntOutsideBase.Num(), *First.Stem.Left(First.Stem.Len() - First.Package.Len()) );
		}
	}
	for( INT i=0; i<GIntOutsideBase.Num(); i++ )
		if( GIntOutsideBase(i).Package==Package )
			return *GIntOutsideBase(i).Stem;
	return NULL;
	unguard;
}

CORE_API const TCHAR* Localize( const TCHAR* Section, const TCHAR* Key, const TCHAR* Package, const TCHAR* LangExt, UBOOL Optional )
{
	guard(Localize);
	TCHAR* Result = appStaticString1024();
	if( !GIsStarted || !GConfig )
	{
		appStrcpy( Result, Key );
		return Result;
	}
	LangExt = LangExt ? LangExt : UObject::GetLanguage();
	const TCHAR* Stem = Package;
	UBOOL LookedOutside = 0;
TryAgain:
	if( !GConfig->GetString( Section, Key, Result, 1024, *(FString(Stem) + TEXT(".") + LangExt) ) )
	{
		// A package without its .int here may have it in a Paths folder.
		if( !LookedOutside )
		{
			LookedOutside = 1;
			const TCHAR* Found = appLocalizationStem( Package );
			if( Found )
			{
				Stem = Found;
				goto TryAgain;
			}
		}
		if( appStricmp(LangExt,TEXT("int"))!=0 )
		{
			LangExt = TEXT("int");
			goto TryAgain;
		}
		if( !Optional )
		{
			debugf( NAME_Localization, TEXT("No localization: %s.%s.%s (%s)"), Package, Section, Key, LangExt );
			// The result holds 1024 characters.
			appStrncpy( Result, *FString::Printf( TEXT("<?%s?%s.%s.%s?>"), LangExt, Package, Section, Key ), 1024 );
		}
	}
	return Result;
	unguard;
}
CORE_API const TCHAR* LocalizeError( const TCHAR* Key, const TCHAR* Package, const TCHAR* LangExt )
{
	return Localize( TEXT("Errors"), Key, Package, LangExt );
}
CORE_API const TCHAR* LocalizeProgress( const TCHAR* Key, const TCHAR* Package, const TCHAR* LangExt )
{
	return Localize( TEXT("Progress"), Key, Package, LangExt );
}
CORE_API const TCHAR* LocalizeQuery( const TCHAR* Key, const TCHAR* Package, const TCHAR* LangExt )
{
	return Localize( TEXT("Query"), Key, Package, LangExt );
}
CORE_API const TCHAR* LocalizeGeneral( const TCHAR* Key, const TCHAR* Package, const TCHAR* LangExt )
{
	return Localize( TEXT("General"), Key, Package, LangExt );
}

#if UNICODE
CORE_API const TCHAR* Localize( const ANSICHAR* Section, const ANSICHAR* Key, const TCHAR* Package, const TCHAR* LangExt, UBOOL Optional )
{
	return Localize( appFromAnsi(Section), appFromAnsi(Key), Package, LangExt, Optional );
}
CORE_API const TCHAR* LocalizeError( const ANSICHAR* Key, const TCHAR* Package, const TCHAR* LangExt )
{
	return LocalizeError( appFromAnsi(Key), Package, LangExt );
}
CORE_API const TCHAR* LocalizeProgress( const ANSICHAR* Key, const TCHAR* Package, const TCHAR* LangExt )
{
	return LocalizeProgress( appFromAnsi(Key), Package, LangExt );
}
CORE_API const TCHAR* LocalizeQuery( const ANSICHAR* Key, const TCHAR* Package, const TCHAR* LangExt )
{
	return LocalizeQuery( appFromAnsi(Key), Package, LangExt );
}
CORE_API const TCHAR* LocalizeGeneral( const ANSICHAR* Key, const TCHAR* Package, const TCHAR* LangExt )
{
	return LocalizeGeneral( appFromAnsi(Key), Package, LangExt );
}
#endif

/*-----------------------------------------------------------------------------
	Names from scripts and packages.
-----------------------------------------------------------------------------*/

//
// Whether a section of an ini is the one that only its owner changes, in a text editor.
//
CORE_API UBOOL appIsServersSection( const TCHAR* Section )
{
	return appStricmp( Section, TEXT("ufront.Servers") )==0;
}

//
// Read that section. Once, at the start.
//
static void ReadServersSection()
{
	guard(ReadServersSection);
	static const struct {const TCHAR* Key; UBOOL* Value;} Keys[] =
	{
		{ TEXT("OriginalServerScripts"),   &GOriginalServerScripts   },
		{ TEXT("OriginalServerSaves"),     &GOriginalServerSaves     },
		{ TEXT("OriginalQueryPasswords"),  &GOriginalQueryPasswords  },
	};
	for( INT i=0; i<ARRAY_COUNT(Keys); i++ )
	{
		GConfig->GetBool( TEXT("ufront.Servers"), Keys[i].Key, *Keys[i].Value );
		if( *Keys[i].Value )
			debugf( NAME_Init, TEXT("[ufront.Servers] %s=True"), Keys[i].Key );
	}
	unguard;
}

//
// Whether a setting names a folder of the game or a program for the logs.
//
CORE_API UBOOL appIsFolderSetting( const TCHAR* Section, const TCHAR* Key )
{
	return
		appStricmp( Section, TEXT("Core.System") )==0
	||	appStricmp( Section, TEXT("Engine.StatLog") )==0
	||	appStrnicmp( Key, TEXT("LocalBatcher"), 12 )==0
	||	appStrnicmp( Key, TEXT("WorldBatcher"), 12 )==0
	||	appStricmp( Key, TEXT("CdPath") )==0;
}

//
// The system and the user ini that the game runs with.
//
static TCHAR GGameInis[2][256] = { TEXT(""), TEXT("") };

//
// Whether an ini file is one to start the game with: one that it runs with, or a mod's complete one.
//
static UBOOL IsGameIni( const TCHAR* Filename, UBOOL IsUser )
{
	guard(IsGameIni);
	if( appStricmp( Filename, GGameInis[IsUser] )==0 )
		return 1;
	if( appStricmp( Filename, TEXT("Default.ini") )==0 || appStricmp( Filename, TEXT("DefUser.ini") )==0 || GFileManager->FileSize( Filename )<=0 )
		return 0;
	return GConfig->GetSectionPrivate( IsUser ? TEXT("Engine.Input") : TEXT("Core.System"), 0, 1, Filename )!=NULL;
	unguard;
}

//
// Whether a setting stays as it is for the script that runs. Keys are saved in the game's own user ini.
//
CORE_API UBOOL appIsProtectedSetting( const TCHAR* Section, const TCHAR* Key, const TCHAR* Filename )
{
	guard(appIsProtectedSetting);
	if( appIsServersSection( Section ) )
		return 1;
	if( !appServerScript() )
		return 0;
	return
		appIsFolderSetting( Section, Key )
	||	(	Filename
		&&	appStricmp( Section, TEXT("Engine.Input") )==0
		&&	appStricmp( Filename, TEXT("User") )!=0
		&&	appStricmp( Filename, TEXT("User.ini") )!=0
		&&	appStricmp( Filename, GGameInis[1] )!=0 );
	unguard;
}

//
// The last part of a path: the name of the file alone.
//
CORE_API const TCHAR* appFileNameOnly( const TCHAR* Path )
{
	for( const TCHAR* c=Path; *c; c++ )
		if( *c=='/' || *c=='\\' || *c==':' )
			Path = c+1;
	return Path;
}

//
// The ini file for the name of a class's config or of an object.
//
CORE_API FString appConfigFileName( const TCHAR* Name )
{
	guard(appConfigFileName);
	if( !appServerScript() )
		return Name;
	FString File = appFileNameOnly( Name );
	if( File.InStr(TEXT("."))!=INDEX_NONE && File.Right(4)!=TEXT(".ini") )
		File += TEXT(".ini");
	return File;
	unguard;
}

//
// The command line for a new start of the game. The options are looked for anywhere in a part, as Parse does.
//
CORE_API FString appRelaunchParms( const TCHAR* Parms )
{
	guard(appRelaunchParms);
	if( GOriginalServerScripts )
		return Parms;
	FString Result;
	while( *Parms )
	{
		// The next part. Quotes keep spaces together.
		FString Part, Text;
		UBOOL   Quoted = 0;
		while( *Parms==' ' )
			Parms++;
		for( ; *Parms && (Quoted || *Parms!=' '); Parms++ )
		{
			TCHAR Char[2] = { (TCHARU)*Parms<' ' ? (TCHAR)' ' : *Parms, 0 };
			Part += Char;
			if( *Parms=='"' )
				Quoted = !Quoted;
			else
				Text += Char;
		}

		static const TCHAR* Options[] = { TEXT("LOG="), TEXT("INI="), TEXT("USERINI="), TEXT("ABSLOG="), TEXT("READINI="), TEXT("EXEC="), TEXT("CDPATH="), TEXT("INPUTTEST="), TEXT("CONSOLECOMMAND="), TEXT("INI:"), TEXT("ALLADMIN") };
		static const TCHAR* Exts   [] = { TEXT(".log"), TEXT(".ini"), TEXT(".ini") };
		UBOOL Allowed = Part.Len()!=0;
		for( INT i=0; i<ARRAY_COUNT(Options) && Allowed; i++ )
		{
			// With its quotes and without.
			for( INT Raw=0; Raw<2; Raw++ )
			{
				for( const TCHAR* Found=appStrfind(Raw ? *Part : *Text,Options[i]); Found && Allowed; Found=appStrfind(Found+1,Options[i]) )
				{
					// Quotes around the value, or around the whole part.
					FString Value = Found + appStrlen(Options[i]);
					if( Raw && Value.Len()>1 && Value.Left(1)==TEXT("\"") && Value.Right(1)==TEXT("\"") )
						Value = Value.Mid( 1, Value.Len()-2 );
					else if( Raw && Part.Left(1)==TEXT("\"") && Value.Right(1)==TEXT("\"") )
						Value = Value.Left( Value.Len()-1 );
					Allowed = i<ARRAY_COUNT(Exts) && Value.Right(4)==Exts[i];
					for( const TCHAR* c=*Value; *c && Allowed; c++ )
						Allowed = appIsAlnum(*c) || *c=='_' || *c=='-' || *c=='.';
					if( Allowed && i )
						Allowed = IsGameIni( *Value, i==2 || (Found-(Raw ? *Part : *Text)>=4 && appStrnicmp( Found-4, TEXT("USER"), 4 )==0) );
				}
			}
		}
		if( Allowed )
			Result += (Result.Len() ? FString(TEXT(" ")) : FString()) + Part;
		else if( Part.Len() )
			debugf( NAME_Warning, TEXT("Relaunch: %s is not allowed"), *Part );
	}
	return Result;
	unguard;
}

//
// Whether an address is one for a web browser or a mail program.
//
CORE_API UBOOL appIsBrowserURL( const TCHAR* URL )
{
	guard(appIsBrowserURL);
	for( const TCHAR* c=URL; *c; c++ )
		if( (TCHARU)*c<=' ' || *c=='"' || *c=='<' || *c=='>' || *c=='|' || *c=='`' )
			return 0;
	return
		appStrnicmp( URL, TEXT("http://"),  7 )==0
	||	appStrnicmp( URL, TEXT("https://"), 8 )==0
	||	appStrnicmp( URL, TEXT("ftp://"),   6 )==0
	||	appStrnicmp( URL, TEXT("mailto:"),  7 )==0;
	unguard;
}

/*-----------------------------------------------------------------------------
	High level file functions.
-----------------------------------------------------------------------------*/

//
// Update file modification time.
//
CORE_API UBOOL appUpdateFileModTime( TCHAR* Filename )
{
	guard(appUpdateFileModTime);
	FArchive* Ar = GFileManager->CreateFileWriter(Filename,FILEWRITE_Append,GNull);
	if( Ar )
	{
		delete Ar;
		return 1;
	}
	return 0;
	unguard;
}

//
// Load a binary file to a dynamic array.
//
CORE_API UBOOL appLoadFileToArray( TArray<BYTE>& Result, const TCHAR* Filename, FFileManager* FileManager )
{
	guard(appLoadFileToArray);
	FArchive* Reader = FileManager->CreateFileReader( Filename );
	if( !Reader )
		return 0;
	Result.Empty();
	Result.Add( Reader->TotalSize() );
	Reader->Serialize( &Result(0), Result.Num() );
	UBOOL Success = Reader->Close();
	delete Reader;
	return Success;
	unguard;
}

//
// Load a text file to an FString.
// Supports all combination of ANSI/Unicode files and platforms.
//
CORE_API UBOOL appLoadFileToString( FString& Result, const TCHAR* Filename, FFileManager* FileManager )
{
	guard(appLoadFileToString);
	FArchive* Reader = FileManager->CreateFileReader( Filename );
	if( !Reader )
		return 0;
	INT Size = Reader->TotalSize();
	TArray<ANSICHAR> Ch( Size+2 );
	Reader->Serialize( &Ch(0), Size );
	UBOOL Success = Reader->Close();
	delete Reader;
	Ch( Size+0 )=0;
	Ch( Size+1 )=0;
	TArray<TCHAR>& ResultArray = Result.GetCharArray();
	ResultArray.Empty();
	if( Size>=2 && !(Size&1) && (BYTE)Ch(0)==0xff && (BYTE)Ch(1)==0xfe )
	{
		// Unicode Intel byte order.
		ResultArray.Add( Size/sizeof(TCHAR) );
		for( INT i=0; i<ResultArray.Num()-1; i++ )
			ResultArray( i ) = FromUnicode( (_WORD)(ANSICHARU)Ch(i*2+2) + (_WORD)(ANSICHARU)Ch(i*2+3)*256 );
	}
	else if( Size>=2 && !(Size&1) && (BYTE)Ch(0)==0xfe && (BYTE)Ch(1)==0xff )
	{
		// Unicode non-Intel byte order.
		ResultArray.Add( Size/sizeof(TCHAR) );
		for( INT i=0; i<ResultArray.Num()-1; i++ )
			ResultArray( i ) = FromUnicode( (_WORD)(ANSICHARU)Ch(i*2+3) + (_WORD)(ANSICHARU)Ch(i*2+2)*256 );
	}
	else
	{
		// ANSI.
		ResultArray.Add( Size+1 );
		for( INT i=0; i<ResultArray.Num()-1; i++ )
			ResultArray( i ) = FromAnsi( Ch(i) );
	}
	ResultArray.Last() = 0;
	return Success;
	unguard;
}

//
// Save a binary array to a file.
//
CORE_API UBOOL appSaveArrayToFile( const TArray<BYTE>& Array, const TCHAR* Filename, FFileManager* FileManager )
{
	guard(appSaveArrayToFile);
	FArchive* Ar = FileManager->CreateFileWriter( Filename );
	if( !Ar )
		return 0;
	Ar->Serialize( const_cast<BYTE*>(&Array(0)), Array.Num() );
	delete Ar;
	return 1;
	unguard;
}

//
// Write the FString to a file.
// Supports all combination of ANSI/Unicode files and platforms.
//
CORE_API UBOOL appSaveStringToFile( const FString& String, const TCHAR* Filename, FFileManager* FileManager )
{
	guard(appSaveStringToFile);
	if( !String.Len() )
		return 0;
	FArchive* Ar = FileManager->CreateFileWriter( Filename );
	if( !Ar )
		return 0;
	UBOOL SaveAsUnicode=0, Success=1;
#if UNICODE
	for( INT i=0; i<String.Len(); i++ )
	{
		if( (*String)[i] != (TCHAR)(ANSICHARU)ToAnsi((*String)[i]) )
		{
			UNICHAR BOM = UNICODE_BOM;
			Ar->Serialize( &BOM, sizeof(BOM) );
			SaveAsUnicode = 1;
			break;
		}
	}
#endif
	if( SaveAsUnicode || sizeof(TCHAR)==1 )
	{
		Ar->Serialize( const_cast<TCHAR*>(*String), String.Len()*sizeof(TCHAR) );
	}
	else
	{
		TArray<ANSICHAR> AnsiBuffer(String.Len());
		for( INT i=0; i<String.Len(); i++ )
			AnsiBuffer(i) = ToAnsi((*String)[i]);
		Ar->Serialize( const_cast<ANSICHAR*>(&AnsiBuffer(0)), String.Len() );
	}
	delete Ar;
	if( !Success )
		GFileManager->Delete( Filename );
	return Success;
	unguard;
}

/*-----------------------------------------------------------------------------
	Files.
-----------------------------------------------------------------------------*/

//
// Case-insensitive match for one search path: does any file in `Dir` have the name `In` (or
// `In` + `Ext`) ignoring case? Fills `Out` with the real, correctly-cased path and returns 1.
//
// `Dir` is a Paths= entry with its wildcard stripped ("../Textures/"); `Ext` is what followed the
// wildcard (".utx"), or NULL for a path that carries none.
//
// This is what a Windows filesystem does for free and a case-sensitive one (Linux, and the web
// build's VFS) does not. It takes the first file that compares equal: on a case-insensitive
// filesystem no directory can hold two such files.
//
static UBOOL appFindFileNoCase( const TCHAR* Dir, const TCHAR* In, const TCHAR* Ext, TCHAR* Out )
{
	guard(appFindFileNoCase);
	TCHAR Spec[256];
	appStrncpy( Spec, Dir, 256 );
	appStrncat( Spec, TEXT("*"), 256 );
	if( Ext )
		appStrncat( Spec, Ext, 256 );
	TArray<FString> Files = GFileManager->FindFiles( Spec, 1, 0 );

	TCHAR InExt[256];
	*InExt = 0;
	if( Ext )
	{
		appStrncpy( InExt, In, 256 );
		appStrncat( InExt, Ext, 256 );
	}
	for( INT i=0; Files.IsValidIndex(i); i++ )
	{
		if( appStricmp( *(Files(i)), In )==0 || (Ext && appStricmp( *(Files(i)), InExt )==0) )
		{
			appStrncpy( Out, Dir, 256 );
			appStrncat( Out, *(Files(i)), 256 );
			if( GFileManager->FileSize( Out ) >= 0 )
			{
				debugf( TEXT("Case-insensitive search: %s -> %s"), In, Out );
				return 1;
			}
		}
	}
	return 0;
	unguard;
}

//
// Find a file.
//
//
// The GUID the package file at Filename carries; 0 = unknown.
//
static UBOOL appPackageFileGuid( const TCHAR* Filename, FGuid& OutGuid )
{
	guard(appPackageFileGuid);
#ifdef __EMSCRIPTEN__
	// No file is read: here a read is a network fetch of the whole file, which deadlocks a join. The page's
	// manifest records every package's GUID at build time (the optional pkgguid ABI module).
	ANSICHAR Hex[33];
	if( !ue_package_guid( appToAnsi( Filename ), Hex ) )
		return 0;
	DWORD* Parts[4] = { &OutGuid.A, &OutGuid.B, &OutGuid.C, &OutGuid.D };
	for( INT i=0; i<4; i++ )
	{
		DWORD V = 0;
		for( INT j=0; j<8; j++ )
		{
			const ANSICHAR C = Hex[i*8+j];
			V = (V << 4) | (C>='0' && C<='9' ? C-'0' : C>='A' && C<='F' ? C-'A'+10 : 0);
		}
		*Parts[i] = V;
	}
	return 1;
#else
	// The summary, as the linker reads it: from FileVersion 68 the GUID ends the first 52 bytes and the generation
	// table follows (a count, then 8 bytes per generation); below 68 the GUID is the last heritage table entry.
	FArchive* Ar = GFileManager->CreateFileReader( Filename, 0, GNull );
	if( !Ar )
		return 0;
	FPackageFileSummary Summary;
	*Ar << Summary;
	const UBOOL IsPackage = !Ar->IsError() && Summary.Tag==PACKAGE_FILE_TAG;
	delete Ar;
	if( IsPackage )
		OutGuid = Summary.Guid;
	return IsPackage;
#endif
	unguard;
}

//
// Is this package file the one a GUID asks for? A join asks by name and GUID: a candidate that does not carry the
// GUID is skipped, and the search goes on to the download cache, which is named by GUID. No GUID: any file matches.
//
static UBOOL appPackageFileIsTheOneAsked( const TCHAR* Filename, const FGuid* Guid, INT ExpectedSize )
{
	guard(appPackageFileIsTheOneAsked);
	if( !Guid )
		return 1;

	// A join or a demo knows the size the server announced: the same size matches with no file opened. A different
	// size is not proof of another build (469 rebuilt stock packages keeping their GUIDs): the file's GUID decides.
	if( ExpectedSize > 0 )
	{
		if( GFileManager->FileSize( Filename ) == ExpectedSize )
			return 1;
		FGuid FileGuid;
		return appPackageFileGuid( Filename, FileGuid ) && FileGuid==*Guid;
	}

	// No size known (a load, where the linker is about to open this very file anyway): read the summary.
	FArchive* Ar = GFileManager->CreateFileReader( Filename, 0, GNull );
	if( !Ar )
		return 1;	// cannot tell: take the file as found
	FPackageFileSummary Summary;
	*Ar << Summary;
	const UBOOL IsPackage = !Ar->IsError() && Summary.Tag==PACKAGE_FILE_TAG;
	delete Ar;
	if( !IsPackage )
		return 1;	// not a package we can read: take it as found
	return Summary.Guid==*Guid;
	unguard;
}

UBOOL appFindPackageFile( const TCHAR* In, const FGuid* Guid, TCHAR* Out, INT ExpectedSize )
{
	guard(appFindPackageFile);
	TCHAR Temp[256];

	// Callers' results hold as many characters as Temp.
	if( appStrlen(In)>=ARRAY_COUNT(Temp) )
		return 0;

	// Don't return it if it's a library.
	if( appStrlen(In)>appStrlen(DLLEXT) && appStricmp( In + appStrlen(In)-appStrlen(DLLEXT), DLLEXT )==0 )
		return 0;

	// If using non-default language, search for internationalized version.
	UBOOL International = (appStricmp(UObject::GetLanguage(),TEXT("int"))!=0);

	// Out holds 256 characters.
	// Try file as specified.
	appStrncpy( Out, In, 256 );
	if( GFileManager->FileSize( Out ) >= 0 && appPackageFileIsTheOneAsked( Out, Guid, ExpectedSize ) )
		return 1;

	// Try all of the predefined paths.
	//
	// Each path is tried exactly and then ignoring case before the next one is considered, so an earlier
	// path wins, as on Windows (`credits.utx` in ../Textures beats `Credits.umx` in ../Music).
	INT DoCd;
	for( DoCd=0; DoCd<(1+(GCdPath[0]!=0)); DoCd++ )
	{
		for( INT i=DoCd; i<GSys->Paths.Num()+(Guid!=NULL); i++ )
		{
			// Get directory only. This does not depend on the language variant below, and the
			// case-insensitive retry at the bottom needs it, so it is computed once per path.
			const TCHAR* Ext;
			*Temp = 0;
			if( DoCd )
			{
				appStrncat( Temp, GCdPath, 256 );
				appStrncat( Temp, TEXT("System") PATH_SEPARATOR, 256 );
			}
			if( i<GSys->Paths.Num() )
			{
				appStrncat( Temp, *GSys->Paths(i), 256 );
				TCHAR* Ext2 = appStrstr(Temp,TEXT("*"));
				if( Ext2 )
					*Ext2++ = 0;
				Ext = Ext2;
			}
			else
			{
				appStrncat( Temp, *GSys->CachePath, 256 );
				appStrncat( Temp, PATH_SEPARATOR, 256 );
				Ext = *GSys->CacheExt;
			}
			// The result has room for as many characters as Temp.
			if( appStrlen(Temp)+Max(appStrlen(In),32)+appStrlen(UObject::GetLanguage())+(Ext ? appStrlen(Ext) : 0)+2>=ARRAY_COUNT(Temp) )
				continue;
			for( INT j=0; j<International+1; j++ )
			{
				appStrncpy( Out, Temp, 256 );
				if( i<GSys->Paths.Num() )
					appStrncat( Out, In, 256 );
				else
					appStrncat( Out, Guid->String(), 256 );

				// Check for file.
				UBOOL Found = 0;
				Found = (GFileManager->FileSize(Out)>=0 && appPackageFileIsTheOneAsked( Out, Guid, ExpectedSize ));
				if( !Found && Ext )
				{
					appStrncat( Out, TEXT("."), 256 );
					if( International-j )
					{
						appStrncat( Out, UObject::GetLanguage(), 256 );
						appStrncat( Out, TEXT("_"), 256 );
					}
					appStrncat( Out, Ext+1, 256 );
					Found = (GFileManager->FileSize( Out )>=0 && appPackageFileIsTheOneAsked( Out, Guid, ExpectedSize ));
				}
				if( Found )
				{
					if( i==GSys->Paths.Num() )
						appUpdateFileModTime( Out );
					return 1;
				}
			}
			// Nothing matched exactly in this directory: try it ignoring case before moving on. Not for
			// the cache directory (i == Paths.Num()), whose files are named after a GUID.
			if( i<GSys->Paths.Num() && appFindFileNoCase( Temp, In, Ext, Out ) && appPackageFileIsTheOneAsked( Out, Guid, ExpectedSize ) )
				return 1;
		}
	}

	// Not found.
	return 0;
	unguard;
}

//
// Create a temporary file.
//
CORE_API void appCreateTempFilename( const TCHAR* Path, TCHAR* Result256 )
{
	guard(appCreateTempFilename);
	static INT i=0;
	do
		appSprintf( Result256, TEXT("%s%04X.tmp"), Path, i++ );
	while( GFileManager->FileSize(Result256)>0 );
	unguard;
}

/*-----------------------------------------------------------------------------
	Init and Exit.
-----------------------------------------------------------------------------*/

//
// General initialization.
//
/*
static UBOOL IsReadOnly( const TCHAR* Filename )
{
	guard(IsReadOnly);
	FArchive* Ar = GFileManager->CreateFileReader(Filename);
	if( Ar )
	{
		delete Ar;
		Ar = GFileManager->CreateFileWriter(Filename,FILEWRITE_Append,GNull);
		if( Ar )
			delete Ar;
		else
			return 1;
	}
	return 0;
	unguard;
}*/
static TCHAR GCmdLine[4096]=TEXT("");	// 4096, as the launchers' buffer
CORE_API const TCHAR* appCmdLine()
{
	return GCmdLine;
}
// A live ini without a [ConfigVersion] Version key was made before the config version: it gets Version=0, written to
// that file alone. An existing Version and every other key stay as they are.
static void appMarkConfigVersion( const TCHAR* Filename )
{
	guard(appMarkConfigVersion);
	TCHAR Version[64];
	if( GFileManager->FileSize(Filename)<0 || GConfig->GetString( TEXT("ConfigVersion"), TEXT("Version"), Version, ARRAY_COUNT(Version), Filename ) )
		return;
	GConfig->SetString( TEXT("ConfigVersion"), TEXT("Version"), TEXT("0"), Filename );
	GConfig->Flush( 0, Filename );
	debugf( NAME_Init, TEXT("Config: %s has no [ConfigVersion]: Version=0 added"), Filename );
	unguard;
}
CORE_API void appInit( const TCHAR* InPackage, const TCHAR* InCmdLine, FMalloc* InMalloc, FOutputDevice* InLog, FOutputDeviceError* InError, FFeedbackContext* InWarn, FFileManager* InFileManager, FConfigCache*(*ConfigFactory)(), UBOOL RequireConfig )
{
	guard(appInit);

	// Init CRC table.
    for( DWORD iCRC=0; iCRC<256; iCRC++ )
		for( DWORD c=iCRC<<24, j=8; j!=0; j-- )
			GCRCTable[iCRC] = c = c & 0x80000000 ? (c << 1) ^ CRC32_POLY : (c << 1);

	// Init log table.
	{for( INT i=0,e=-1,c=0; i<=256; i++ )
	{
		GLogs[i] = e+1;
		if( !i || ++c>=(1<<e) )
			c=0, e++;
	}}

	// Command line.
	#if _MSC_VER
		if( *InCmdLine=='\"' )
		{
			InCmdLine++;
			while( *InCmdLine && *InCmdLine!='\"' )
				InCmdLine++;
			if( *InCmdLine )
				InCmdLine++;
		}
		while( *InCmdLine && *InCmdLine!=' ' )
			InCmdLine++;
		if( *InCmdLine )
			InCmdLine++;
	#endif
	appStrncpy( GCmdLine, InCmdLine, ARRAY_COUNT(GCmdLine) );	// bounded

	// Error history.
	appStrcpy( GErrorHist, TEXT("General protection fault!\r\n\r\nHistory: ") );

	// Subsystems.
	GLog         = InLog;
	GError       = InError;
	GWarn        = InWarn;
	GFileManager = InFileManager;

	// Memory allocator.
	GMalloc = InMalloc;
	GMalloc->Init();

	// Init names.
	FName::StaticInit();

	// Platform specific pre-init.
	appPlatformPreInit();

	// Switch into executable's directory.
	GFileManager->SetDefaultDirectory( appBaseDir() );

	// Command line.
	debugf( NAME_Init, TEXT("Version: %i"), ENGINE_VERSION );
	debugf( NAME_Init, TEXT("Compiled: %s %s"), appFromAnsi(__DATE__), appFromAnsi(__TIME__) );
	debugf( NAME_Init, TEXT("Command line: %s"), appCmdLine() );
	debugf( NAME_Init, TEXT("Base directory: %s"), appBaseDir() );
	debugf( NAME_Init, TEXT("Character set: %s"), sizeof(TCHAR)==1 ? TEXT("ANSI") : TEXT("Unicode") );

	// Parameters.
	GIsStrict = ParseParam( appCmdLine(), TEXT("STRICT") );
	GUfrontLog = ParseParam( appCmdLine(), TEXT("UFRONTLOG") );

	// Ini.
	TCHAR GIni[256]=TEXT("");
	if( !Parse( appCmdLine(), TEXT("INI="), GIni, 256 ) )
		appSprintf( GIni, TEXT("%s.ini"), InPackage );
	if( GFileManager->FileSize(GIni)>=0 )
	{
		/* Hey Mark Poesch, I took this out because CD installations copy read-only attribs! */
		//if( IsReadOnly(GIni) )
		//	appErrorf( LocalizeError("IniReadOnly"), GIni );
	}
	else if( RequireConfig )
	{
		// Create Package.ini from default.ini.
		FString S;
		if( !appLoadFileToString( S, TEXT("Default.ini"), GFileManager ) )
			appErrorf( TEXT("%s"), *FillText( LocalizeError("MisingIni"), "Default.ini" ) );
		appSaveStringToFile( S, GIni );
	}

	// User Ini.
	TCHAR GUserIni[256]=TEXT("");
	if( !Parse( appCmdLine(), TEXT("USERINI="), GUserIni, 256 ) )
		appStrcpy( GUserIni, TEXT("User.ini") );
	if( GFileManager->FileSize(GUserIni)>=0 )
	{
		/* Hey Mark Poesch, I took this out because CD installations copy read-only attribs! */
		//if( IsReadOnly(GUserIni) )
		//	appErrorf( LocalizeError("IniReadOnly"), GUserIni );
	}
	else if( RequireConfig )
	{
		// Create User.ini from DefUser.ini.
		FString S;
		if( !appLoadFileToString( S, TEXT("DefUser.ini"), GFileManager ) )
			appErrorf( TEXT("%s"), *FillText( LocalizeError("MisingIni"), "DefUser.ini" ) );
		appSaveStringToFile( S, GUserIni );
	}

 	// Init config.
	GConfig = ConfigFactory();
	GConfig->Init( GIni, GUserIni, RequireConfig );
	appStrcpy( GGameInis[0], GIni );
	appStrcpy( GGameInis[1], GUserIni );
	appMarkConfigVersion( GIni );
	appMarkConfigVersion( GUserIni );
	ReadServersSection();
	appApplyIniOverrides();

	// Language.
	TCHAR Temp[256];
	if( GConfig->GetString( TEXT("Engine.Engine"), TEXT("Language"), Temp, ARRAY_COUNT(Temp) ) )
		UObject::SetLanguage( Temp );
	// Say which language this run uses, so a log alone tells which localisation the menus come from.
	debugf( NAME_Init, TEXT("Language: %s"), UObject::GetLanguage() );

	// Object initialization.
	UObject::StaticInit();

	// Memory initalization.
	GMem.Init( 65536 );

	// Cd path.
	if( !Parse( appCmdLine(), TEXT("CDPATH="), GCdPath, 256 ) )
	{
		GConfig->GetString( TEXT("Engine.Engine"), TEXT("CdPath"), GCdPath, 256 );
		if( GFileManager->FileSize(TEXT("..\\Textures\\Palettes.utx"))>=0 )//oldver
			appStrcpy( GCdPath, TEXT("") );
	}
	if( *GCdPath && GCdPath[appStrlen(GCdPath)-1]!=PATH_SEPARATOR[0] )
		appStrcat( GCdPath, PATH_SEPARATOR );
	if( *GCdPath )
		debugf( TEXT("Cd Path: %s"), GCdPath );

	// Platform specific init.
	appPlatformInit();

	unguard;
}

//
// Pre-shutdown.
// Called from within guarded exit code, only during non-error exits.
//
CORE_API void appPreExit()
{
	guard(appPreExit);

	debugf( NAME_Exit, TEXT("Preparing to exit.") );
	appPlatformPreExit();
	GMem.Exit();
	UObject::StaticExit();

	unguard;
}

//
// Shutdown.
// Called outside guarded exit code, during all exits (including error exits).
//
void appExit()
{
	guard(appExit);
	debugf( NAME_Exit, TEXT("Exiting.") );
	appPlatformExit();
	if( GConfig )
	{
		GConfig->Exit();
		delete GConfig;
		GConfig = NULL;
	}
	FName::StaticExit();
	if( !GIsCriticalError )
		GMalloc->DumpAllocs();
	unguard;
}

/*-----------------------------------------------------------------------------
	String conversion.
-----------------------------------------------------------------------------*/

// TCHAR to ANSICHAR.
CORE_API const ANSICHAR* appToAnsi( const TCHAR* Str )
{
#if UNICODE
	guard(appToAnsi);
	if( !Str )
		return NULL;
	ANSICHAR* ACh = appAnsiStaticString1024();
	INT Count;
	for( Count=0; Count<1024-1 && Str[Count]; Count++ )
		ACh[Count] = ToAnsi( Str[Count] );
	ACh[Count] = 0;
	return ACh;
	unguard;
#else
	return Str;
#endif
}

// TCHAR to UNICHAR.
CORE_API const UNICHAR* appToUnicode( const TCHAR* Str )
{
#if UNICODE
	return Str;
#else
	guard(appToUnicode);
	if( !Str )
		return NULL;
	static UNICHAR UCh[1024];
	INT Count;
	for( Count=0; Count<ARRAY_COUNT(UCh)-1 && Str[Count]; Count++ )
		UCh[Count] = ToUnicode( Str[Count] );
	UCh[Count] = 0;
	return UCh;
	unguard;
#endif
}

// ANSICHAR to TCHAR.
CORE_API const TCHAR* appFromAnsi( const ANSICHAR* ACh )
{
#if UNICODE
	guard(appFromAnsi);
	if( !ACh )
		return NULL;
	TCHAR* Ch = appStaticString1024();
	INT Count;
	for( Count=0; Count<1024-1 && ACh[Count]; Count++ )
		Ch[Count] = FromAnsi( ACh[Count] );
	Ch[Count] = 0;
	return Ch;
	unguard;
#else
	return ACh;
#endif
}

// UNICHAR to TCHAR.
CORE_API const TCHAR* appFromUnicode( const UNICHAR* UCh )
{
#if UNICODE
	return UCh;
#else
	guard(appFromUnicode);
	if( !UCh )
		return NULL;
	TCHAR* Ch = appStaticString1024();
	INT Count;
	for( Count=0; Count<1024-1 && UCh[Count]; Count++ )
		Ch[Count] = FromUnicode( UCh[Count] );
	Ch[Count] = 0;
	return Ch;
	unguard;
#endif
}

/*-----------------------------------------------------------------------------
	Error handling.
-----------------------------------------------------------------------------*/

//
// Unwind the stack.
//
CORE_API void VARARGS appUnwindf( const TCHAR* Fmt, ... )
{
	// GIsCriticalError is left to the fatal path (FOutputDeviceAnsiError::Serialize sets it before it throws).
	// unguard calls this for every exception passing through a guarded scope, and most are recoverable load
	// failures the loaders catch; latching the flag here would make every later ~UObject skip its cleanup
	// (UnObj.cpp) and gag the log (FOutputDeviceFile::Serialize).

	TCHAR TempStr[4096];
	GET_VARARGS( TempStr, ARRAY_COUNT(TempStr), Fmt );

	// Accumulate the History chain only for a real error, not for every recovered load failure.
	if( GIsCriticalError )
	{
		static INT Count=0;
		if( Count++ )
			appStrncat( GErrorHist, TEXT(" <- "), ARRAY_COUNT(GErrorHist) );
		appStrncat( GErrorHist, TempStr, ARRAY_COUNT(GErrorHist) );
	}

	debugf( NAME_Critical, TEXT("%s"), TempStr );
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
