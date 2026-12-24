/*=============================================================================
	HTTPDownload.cpp: Unreal HTTP file download.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Jack Porter.
=============================================================================*/

#include "IpDrvPrivate.h"
#include "HTTPDownload.h"
#include "WebHttp.h"

/*-----------------------------------------------------------------------------
	UHTTPDownload implementation.
-----------------------------------------------------------------------------*/

//
// Put a socket in non-blocking mode: fcntl on BSD sockets, ioctlsocket on WinSock.
//
static UBOOL HTTPSetNonBlocking( SOCKET Socket )
{
	#if __BSD_SOCKETS__
	INT pd_flags = fcntl( Socket, F_GETFL, 0 );
	pd_flags |= O_NONBLOCK;
	return fcntl( Socket, F_SETFL, pd_flags ) == 0;
	#else
	DWORD NoBlock = 1;
	return ioctlsocket( Socket, FIONBIO, &NoBlock ) == 0;
	#endif
}

UHTTPDownload::UHTTPDownload()
{
	guard(UHTTPDownload::UHTTPDownload);
	ServerSocket = INVALID_SOCKET;
	ResolveInfo  = NULL;
	HTTPState    = HTTP_Initialized;
	ConnectStartTime = 0.0;
#ifdef __EMSCRIPTEN__
	WebHandle = -1;
	WebActivityTime = 0.0;
#endif
	unguard;
}

void UHTTPDownload::StaticConstructor()
{
	guard(UHTTPDownload::StaticConstructor);
	// As v436 does, the last two register UDownload's DownloadParams and UseCompression, so the ini's
	// `[IpDrv.HTTPDownload]` values are what the server sends as `DLMGR PARAMS=` and `COMPRESSION=`.
	new(GetClass(),TEXT("ProxyServerHost"),RF_Public)UStrProperty ( CPP_PROPERTY(ProxyServerHost), TEXT("Settings"), CPF_Config );
	new(GetClass(),TEXT("ProxyServerPort"),RF_Public)UIntProperty ( CPP_PROPERTY(ProxyServerPort), TEXT("Settings"), CPF_Config );
	new(GetClass(),TEXT("RedirectToURL"),  RF_Public)UStrProperty ( CPP_PROPERTY(DownloadParams),  TEXT("Settings"), CPF_Config );
	new(GetClass(),TEXT("UseCompression"), RF_Public)UBoolProperty( CPP_PROPERTY(UseCompression),  TEXT("Settings"), CPF_Config );
	unguard;
}

void UHTTPDownload::Serialize( FArchive& Ar )
{
	guard(UHTTPDownload::Serialize);
	Super::Serialize( Ar );
	Ar << ReceivedData << Headers << DownloadURL;
	unguard;
}

void UHTTPDownload::Destroy()
{
	guard(UHTTPDownload::Destroy);
#ifdef __EMSCRIPTEN__
	WebClose();
#endif
	if( ServerSocket != INVALID_SOCKET )
	{
		closesocket( ServerSocket );
		ServerSocket = INVALID_SOCKET;
	}
	Super::Destroy();
	unguard;
}

void UHTTPDownload::ReceiveFile( UNetConnection* InConnection, INT InPackageIndex, const TCHAR* Params, UBOOL InCompression )
{
	guard(UHTTPDownload::ReceiveFile);
	UDownload::ReceiveFile( InConnection, InPackageIndex, Params, InCompression );

	if( !Params || !*Params )
		return;
	IsCompressed = InCompression;

	FPackageInfo& PkgInfo = Connection->PackageMap->List( PackageIndex );
	FURL Base( NULL, TEXT(""), TRAVEL_Absolute );
	Base.Port = 80;

	// As v436 does, the server's FNAME= is appended to RedirectToURL as is: no %guid%/%ext%/%file%
	// substitution and no URL escaping.
	FString File   = *PkgInfo.URL;
	FString StrURL = Params;
	if( IsCompressed )
		DownloadURL = FURL( &Base, *(StrURL + File + TEXT(".uz")), TRAVEL_Relative );
	else
		DownloadURL = FURL( &Base, *(StrURL + File), TRAVEL_Relative );

	// A control character would end the request line and start another: no URL has one.
	FString Whole = DownloadURL.String();
	for( const TCHAR* Ch=*Whole; *Ch; Ch++ )
		if( (BYTE)*Ch < ' ' )
		{
			DownloadError( LocalizeError(TEXT("ConnectionFailed"),TEXT("Engine")) );
			HTTPState = HTTP_Closed;
			return;
		}

#ifdef __EMSCRIPTEN__
	// No sockets and no resolver in a browser: fetch through GWebHttp, or fail at once.
	WebReceiveFile();
	return;
#endif
	const TCHAR* h = (*(*ProxyServerHost)) ? *ProxyServerHost : *DownloadURL.Host;
	DWORD addr = inet_addr( appToAnsi(h) );
	if( addr==INADDR_NONE )
	{
		ResolveInfo = new FResolveInfo( h );
		HTTPState = HTTP_Resolving;
	}
	else
	{
		ServerAddr.sin_addr = *((in_addr*)&addr);
		debugf( TEXT("Decoded IP %s (%s)"), h, *IpString(ServerAddr.sin_addr) );
		HTTPState = HTTP_Resolved;
	}

	// Show progress while connecting.
	ReceiveData( NULL, 0 );
	unguard;
}

void UHTTPDownload::Tick()
{
	guard(UHTTPDownload::Tick);
#ifdef __EMSCRIPTEN__
	WebTick();
	return;
#endif
	switch( HTTPState )
	{
	case HTTP_Resolving:
	{
		check(ResolveInfo);
		if( !ResolveInfo->Resolved() )
		{
			// Host name still resolving.
			break;
		}
		else if( ResolveInfo->GetError() )
		{
			// Host name resolution just now failed.
			DownloadError( *FString::Printf( LocalizeError(TEXT("InvalidUrl"),TEXT("Engine")), (*(*ProxyServerHost)) ? *ProxyServerHost : *DownloadURL.Host ) );
			HTTPState = HTTP_Closed;
			delete ResolveInfo;
			ResolveInfo = NULL;
			return;
		}
		else
		{
			// Host name resolution just now succeeded.
			debugf( TEXT("Resolved %s (%s)"), ResolveInfo->GetHostName(), *IpString(ResolveInfo->GetAddr()) );
			ServerAddr.sin_addr = ResolveInfo->GetAddr();
			delete ResolveInfo;
			ResolveInfo = NULL;
			HTTPState = HTTP_Resolved;
		}
		break;
	}
	case HTTP_Resolved:
	{
		ServerAddr.sin_family = AF_INET;
		ServerAddr.sin_port   = htons( (*(*ProxyServerHost)) ? ProxyServerPort : DownloadURL.Port );

		// Connect.
		ServerSocket = socket( AF_INET, SOCK_STREAM, IPPROTO_TCP );
		INT optval = 1;
		setsockopt( ServerSocket, SOL_SOCKET, SO_REUSEADDR, (const char*)&optval, sizeof(INT) );
		if( ServerSocket == INVALID_SOCKET )
		{
			DownloadError( LocalizeError(TEXT("ConnectionFailed"),TEXT("Engine")) );
			HTTPState = HTTP_Closed;
			return;
		}
		LINGER ling;
		ling.l_onoff  = 1;
		ling.l_linger = 0;
		setsockopt( ServerSocket, SOL_SOCKET, SO_LINGER, (LPSTR)&ling, sizeof(ling) );

		LocalAddr.sin_family = AF_INET;
		LocalAddr.sin_addr   = getlocalbindaddr( *GLog );
		LocalAddr.sin_port   = 0;
		if( !bindnextport( ServerSocket, &LocalAddr, 20, 1 ) )
		{
			debugf( NAME_DevNet, TEXT("HTTPDownload: bind() failed") );
			DownloadError( LocalizeError(TEXT("ConnectionFailed"),TEXT("Engine")) );
			HTTPState = HTTP_Closed;
			return;
		}
		HTTPSetNonBlocking( ServerSocket );
		if( connect( ServerSocket, (SOCKADDR*)&ServerAddr, sizeof(ServerAddr) ) == SOCKET_ERROR )
		{
			// A pending non-blocking connect() reports WSAEWOULDBLOCK on WinSock, EINPROGRESS on BSD sockets.
			INT Error = WSAGetLastError();
			#if __BSD_SOCKETS__
			UBOOL Pending = ( Error==WSAEWOULDBLOCK || Error==EINPROGRESS );
			#else
			UBOOL Pending = ( Error==WSAEWOULDBLOCK );
			#endif
			if( !Pending )
			{
				debugf( NAME_DevNet, TEXT("HTTPDownload: connect() failed") );
				DownloadError( LocalizeError(TEXT("ConnectionFailed"),TEXT("Engine")) );
				HTTPState = HTTP_Closed;
				return;
			}
		}
		ConnectStartTime = appSeconds();
		HTTPState = HTTP_Connecting;
		break;
	}
	case HTTP_Connecting:
	{
		// Check for writability: a writable socket means the connection attempt succeeded.
		INT Ready = SocketReady( ServerSocket, SOCKET_Writable, 0 );
		if( Ready == SOCKET_ERROR )
		{
			debugf( NAME_DevNet, TEXT("HTTPDownload: select() failed") );
			DownloadError( LocalizeError(TEXT("ConnectionFailed"),TEXT("Engine")) );
			HTTPState = HTTP_Closed;
			return;
		}
		else if( Ready == 0 )
		{
			if( appSeconds() - ConnectStartTime > 30 )
			{
				debugf( NAME_DevNet, TEXT("HTTPDownload: connection timed out") );
				DownloadError( LocalizeError(TEXT("ConnectionFailed"),TEXT("Engine")) );
				HTTPState = HTTP_Closed;
			}
			return;
		}

		// Connected: send the HTTP request.
		FString Request = FString::Printf
		(
			TEXT("GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: Unreal\r\nConnection: close\r\n\r\n"),
			(*(*ProxyServerHost)) ? *DownloadURL.String() : *(FString(TEXT("/")) + DownloadURL.Map),
			(*(*ProxyServerHost)) ? *ProxyServerHost      : *DownloadURL.Host
		);
		send( ServerSocket, appToAnsi(*Request), Request.Len(), 0 );
		HTTPState = HTTP_ReceivingHeader;
		break;
	}
	case HTTP_ReceivingHeader:
	{
		FetchData();
		if( Headers.Num()>256 || ReceivedData.Num()>65536 )
		{
			// No server has that much to say before the file.
			DownloadError( *FString::Printf( LocalizeError(TEXT("InvalidUrl"),TEXT("Engine")), *DownloadURL.String() ) );
			HTTPState = HTTP_Closed;
			return;
		}
		for( INT i=0; i<ReceivedData.Num(); i++ )
		{
			if( ReceivedData(i)==13 || ReceivedData(i)==10 )
			{
				UBOOL EOH = i==0;
				ReceivedData(i) = 0;
				Headers(Headers.AddZeroed()) = appFromAnsi( (ANSICHAR*)&ReceivedData(0) );
				if( i<ReceivedData.Num()-1 && (ReceivedData(i+1)==13 || ReceivedData(i+1)==10) )
					i++;
				ReceivedData.Remove( 0, i+1 );
				if( EOH )
				{
					// Check we got a 200 OK.
					if( Headers(0).Mid(Headers(0).InStr(TEXT(" ")),5) != TEXT(" 200 ") )
					{
						DownloadError( *FString::Printf( LocalizeError(TEXT("InvalidUrl"),TEXT("Engine")), *DownloadURL.String() ) );
						HTTPState = HTTP_Closed;
						return;
					}
					// As v436 does, check Content-Length against FileSize only when uncompressed: a
					// compressed file is not the size the package map knows.
					if( !IsCompressed )
					{
						for( i=0; i<Headers.Num(); i++ )
						{
							if( Headers(i).Caps().Left(16) == TEXT("CONTENT-LENGTH: ") )
							{
								if( appAtoi( *Headers(i).Mid(16) ) != Info->FileSize )
								{
									DownloadError( LocalizeError(TEXT("NetSize"),TEXT("Engine")) );
									HTTPState = HTTP_Closed;
									return;
								}
							}
						}
					}
					HTTPState = HTTP_ReceivingData;
					break;
				}
				FetchData();
				i = -1;
			}
		}
		break;
	}
	case HTTP_ReceivingData:
	{
		while( ReceivedData.Num() || FetchData() )
		{
			if( ReceivedData.Num() > 0 )
			{
				INT Count = Transfered + ReceivedData.Num() > Info->FileSize ? Info->FileSize - Transfered : ReceivedData.Num();
				if( Count > 0 )
					ReceiveData( &ReceivedData(0), Count );
				else
					HTTPState = HTTP_Closed;
				ReceivedData.Empty();
			}
		}
		break;
	}
	case HTTP_Closed:
	{
		DownloadDone();
		return;
	}
	}
	unguard;
}

UBOOL UHTTPDownload::FetchData()
{
	guard(UHTTPDownload::FetchData);
	BYTE Buf[1024];
	INT Bytes = recv( ServerSocket, (char*)Buf, 1024, 0 );
	if( Bytes == 0 )
	{
		// Close received.
		HTTPState = HTTP_Closed;
		return 0;
	}
	if( Bytes != SOCKET_ERROR )
	{
		appMemcpy( &ReceivedData(ReceivedData.Add(Bytes)), Buf, Bytes );
		return 1;
	}
	if( WSAGetLastError() == WSAEWOULDBLOCK )
		return 0;	// No data.

	debugf( NAME_DevNet, TEXT("HTTPDownload: recv() failed") );
	DownloadError( LocalizeError(TEXT("ConnectionFailed"),TEXT("Engine")) );
	HTTPState = HTTP_Closed;
	return 0;
	unguard;
}

UBOOL UHTTPDownload::TrySkipFile()
{
	guard(UHTTPDownload::TrySkipFile);
	if( Super::TrySkipFile() )
	{
		HTTPState = HTTP_Closed;
		Connection->Logf( TEXT("SKIP GUID=%s"), Info->Guid.String() );
		return 1;
	}
	return 0;
	unguard;
}

#ifdef __EMSCRIPTEN__
/*-----------------------------------------------------------------------------
	The web build: no sockets, so the fetch goes through the GWebHttp hook table.
	With no hook the download fails at once, and the engine moves on to the next
	download manager the server named.
-----------------------------------------------------------------------------*/

FWebHttpHooks* GWebHttp = NULL;

#define WEBHTTP_READ_SIZE		(256*1024)	// one Read()
#define WEBHTTP_READS_PER_TICK	8			// so one tick hands the file writer at most 2 MB
#define WEBHTTP_STALL_SECONDS	30			// the native path's connect timeout, applied to any silence

void UHTTPDownload::WebReceiveFile()
{
	guard(UHTTPDownload::WebReceiveFile);

	// The URL the native path requests, unescaped as v436 sends it. The scheme is kept, so an https
	// redirect works here, unlike over the native plain socket.
	const UBOOL bSecure = DownloadURL.Protocol.Caps()==TEXT("HTTPS");
	FString Url = FString::Printf( TEXT("%s://%s"), bSecure ? TEXT("https") : TEXT("http"), *DownloadURL.Host );
	if( DownloadURL.Port!=80 && !(bSecure && DownloadURL.Port==443) )
		Url += FString::Printf( TEXT(":%i"), DownloadURL.Port );
	Url += FString(TEXT("/")) + DownloadURL.Map;

	WebHandle = GWebHttp ? GWebHttp->Open( Connection, appToAnsi(*Url) ) : -1;
	if( WebHandle < 0 )
	{
		// Nobody can fetch for this connection. Tick() reports it and the next manager takes over.
		debugf( NAME_DevNet, TEXT("HTTPDownload: no web fetch available for this connection") );
		DownloadError( LocalizeError(TEXT("ConnectionFailed"),TEXT("Engine")) );
		HTTPState = HTTP_Closed;
		return;
	}
	debugf( TEXT("HTTPDownload: fetching %s"), *Url );
	WebActivityTime = appSeconds();
	// HTTP_ReceivingHeader: waiting for the response to begin (the hook parses the header).
	HTTPState = HTTP_ReceivingHeader;

	// Show progress while connecting.
	ReceiveData( NULL, 0 );
	unguard;
}

void UHTTPDownload::WebTick()
{
	guard(UHTTPDownload::WebTick);
	if( HTTPState==HTTP_Closed )
	{
		// As on the native path, nothing may follow DownloadDone(): it can start the next download,
		// which deletes this object.
		WebClose();
		DownloadDone();
		return;
	}
	if( WebHandle < 0 )
		return;

	INT Status=WEBHTTP_Failed, Received=0, Total=-1;
	if( !GWebHttp || GWebHttp->Poll( WebHandle, &Status, &Received, &Total )!=0 )
		Status = WEBHTTP_Failed;
	if( Status==WEBHTTP_Failed )
	{
		debugf( TEXT("HTTPDownload: fetch failed after %i bytes"), Transfered );
		DownloadError( *FString::Printf( LocalizeError(TEXT("InvalidUrl"),TEXT("Engine")), *DownloadURL.String() ) );
		HTTPState = HTTP_Closed;
		return;
	}

	if( HTTPState==HTTP_ReceivingHeader && Status!=WEBHTTP_Pending )
	{
		// The response has begun. As on the native path, a compressed file is not the size the package
		// map knows, so only the uncompressed case is checked against FileSize.
		if( !IsCompressed && Total>0 && Total!=Info->FileSize )
		{
			DownloadError( LocalizeError(TEXT("NetSize"),TEXT("Engine")) );
			HTTPState = HTTP_Closed;
			return;
		}
		HTTPState = HTTP_ReceivingData;
	}

	UBOOL bGotData = 0;
	if( HTTPState==HTTP_ReceivingData )
	{
		if( ReceivedData.Num() < WEBHTTP_READ_SIZE )
			ReceivedData.Add( WEBHTTP_READ_SIZE - ReceivedData.Num() );
		for( INT i=0; i<WEBHTTP_READS_PER_TICK; i++ )
		{
			INT Count = GWebHttp->Read( WebHandle, &ReceivedData(0), WEBHTTP_READ_SIZE );
			if( Count <= 0 )
				break;
			ReceiveData( &ReceivedData(0), Count );
			bGotData = 1;
			if( *Error )
			{
				// The cache file could not be written: more bytes will not help.
				HTTPState = HTTP_Closed;
				return;
			}
		}
	}

	if( Status==WEBHTTP_Done )
	{
		// Done is only reported once the whole body has been read.
		HTTPState = HTTP_Closed;
	}
	else if( bGotData )
	{
		WebActivityTime = appSeconds();
	}
	else if( appSeconds() - WebActivityTime > WEBHTTP_STALL_SECONDS )
	{
		debugf( NAME_DevNet, TEXT("HTTPDownload: fetch stalled") );
		DownloadError( LocalizeError(TEXT("ConnectionFailed"),TEXT("Engine")) );
		HTTPState = HTTP_Closed;
	}
	unguard;
}

void UHTTPDownload::WebClose()
{
	guard(UHTTPDownload::WebClose);
	if( WebHandle >= 0 )
	{
		if( GWebHttp )
			GWebHttp->Close( WebHandle );
		WebHandle = -1;
	}
	ReceivedData.Empty();
	unguard;
}
#endif

IMPLEMENT_CLASS(UHTTPDownload);

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
