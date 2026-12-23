/*=============================================================================
	UnClass.cpp: Object class implementation.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

#include "CorePrivate.h"

#define VF_HASH_VARIABLES 0 /* Undecided!! */

/*-----------------------------------------------------------------------------
	FPropertyTag.
-----------------------------------------------------------------------------*/

//
// A tag describing a class property, to aid in serialization.
//
struct FPropertyTag
{
	// Archive for counting property sizes.
	class FArchiveCountSize : public FArchive
	{
	public:
		FArchiveCountSize( FArchive& InSaveAr )
		: Size(0), SaveAr(InSaveAr)
		{
			ArIsSaving     = InSaveAr.IsSaving();
			ArIsPersistent = InSaveAr.IsPersistent();
		}
		INT Size;
	private:
		FArchive& SaveAr;
		FArchive& operator<<( UObject*& Obj )
		{
			INT Index = SaveAr.MapObject(Obj);
			return *this << AR_INDEX(Index);
		}
		FArchive& operator<<( FName& Name )
		{
			INT Index = SaveAr.MapName(&Name);
			return *this << AR_INDEX(Index);
		}
		void Serialize( void* V, INT Length )
		{
			Size += Length;
		}
	};

	// Variables.
	BYTE	Type;		// Type of property, 0=end.
	BYTE	Info;		// Packed info byte.
	FName	Name;		// Name of property.
	FName	ItemName;	// Struct name if UStructProperty.
	INT		Size;       // Property size.
	INT		ArrayIndex;	// Index if an array; else 0.

	// Constructors.
	FPropertyTag()
	{}
	FPropertyTag( FArchive& InSaveAr, UProperty* Property, INT InIndex, BYTE* Value )
	:	Type		( Property->GetID() )
	,	Name		( Property->GetFName() )
	,	ItemName	( NAME_None     )
	,	Size		( 0             )
	,	ArrayIndex	( InIndex       )
	,	Info		( Property->GetID() )
	{
		// Handle structs.
		UStructProperty* StructProperty = Cast<UStructProperty>( Property );
		if( StructProperty )
			ItemName = StructProperty->Struct->GetFName();

		// Set size.
		FArchiveCountSize ArCount( InSaveAr );
		SerializeTaggedProperty( ArCount, Property, Value );
		Size = ArCount.Size;

		// Update info bits.
		Info |=
		(	Size==1		? 0x00
		:	Size==2     ? 0x10
		:	Size==4     ? 0x20
		:	Size==12	? 0x30
		:	Size==16	? 0x40
		:	Size<=255	? 0x50
		:	Size<=65536 ? 0x60
		:			      0x70);
		UBoolProperty* Bool = Cast<UBoolProperty>( Property );
		if( ArrayIndex || (Bool && (*(BITFIELD*)Value & Bool->BitMask)) )
			Info |= 0x80;
	}

	// Serializer.
	friend FArchive& operator<<( FArchive& Ar, FPropertyTag& Tag )
	{
		static TCHAR PrevTag[NAME_SIZE]=TEXT("");
		guard(FPropertyTag<<);
		BYTE SizeByte;
		_WORD SizeWord;
		INT SizeInt;

		// Name.
		guard(TagName);
		Ar << Tag.Name;
		if( Tag.Name == NAME_None )
			return Ar;
		appStrcpy( PrevTag, *Tag.Name );
		unguard;

		// Packed info byte:
		// Bit 0..3 = raw type.
		// Bit 4..6 = serialized size: [1 2 4 12 16 byte word int].
		// Bit 7    = array flag.
		Ar << Tag.Info;
		Tag.Type = Tag.Info & 0x0f;
		if( Tag.Type == NAME_StructProperty )
			Ar << Tag.ItemName;
		switch( Tag.Info & 0x70 )
		{
			case 0x00:
				Tag.Size = 1;
				break;
			case 0x10:
				Tag.Size = 2;
				break;
			case 0x20:
				Tag.Size = 4;
				break;
			case 0x30:
				Tag.Size = 12;
				break;
			case 0x40:
				Tag.Size = 16;
				break;
			case 0x50:
				SizeByte =  Tag.Size;
				Ar       << SizeByte;
				Tag.Size =  SizeByte;
				break;
			case 0x60:
				SizeWord =  Tag.Size;
				Ar       << SizeWord;
				Tag.Size =  SizeWord;
				break;
			case 0x70:
				SizeInt		=  Tag.Size;
				Ar          << SizeInt;
				Tag.Size    =  SizeInt;
				break;
		}
		if( (Tag.Info&0x80) && Tag.Type!=NAME_BoolProperty )
		{
			BYTE B
			=	(Tag.ArrayIndex<=127  ) ? (Tag.ArrayIndex    )
			:	(Tag.ArrayIndex<=16383) ? (Tag.ArrayIndex>>8 )+0x80
			:	                          (Tag.ArrayIndex>>24)+0xC0;
			Ar << B;
			if( (B & 0x80)==0 )
			{
				Tag.ArrayIndex = B;
			}
			else if( (B & 0xC0)==0x80 )
			{
				BYTE C = Tag.ArrayIndex & 255;
				Ar << C;
				Tag.ArrayIndex = ((INT)(B&0x7F)<<8) + ((INT)C);
			}
			else
			{
				BYTE C = Tag.ArrayIndex>>16;
				BYTE D = Tag.ArrayIndex>>8;
				BYTE E = Tag.ArrayIndex;
				Ar << C << D << E;
				Tag.ArrayIndex = ((INT)(B&0x3F)<<24) + ((INT)C<<16) + ((INT)D<<8) + ((INT)E);
			}
		}
		else Tag.ArrayIndex = 0;
		return Ar;
		unguardf(( TEXT("(After %s)"), PrevTag ));
	}

	// Property serializer.
	void SerializeTaggedProperty( FArchive& Ar, UProperty* Property, BYTE* Value )
	{
		guard(FPropertyTag::SerializeTaggedProperty);
		if( Property->GetClass()==UBoolProperty::StaticClass() )
		{
			UBoolProperty* Bool = (UBoolProperty*)Property;
			check(Bool->BitMask!=0);
			if( Ar.IsLoading() )				
			{
				if( Info&0x80)	*(BITFIELD*)Value |=  Bool->BitMask;
				else			*(BITFIELD*)Value &= ~Bool->BitMask;
			}
		}
		else
		{
			Property->SerializeItem( Ar, Value );
		}
		unguard;
	}
};

/*-----------------------------------------------------------------------------
	UField implementation.
-----------------------------------------------------------------------------*/

UField::UField( ENativeConstructor, UClass* InClass, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags, UField* InSuperField )
: UObject				( EC_NativeConstructor, InClass, InName, InPackageName, InFlags )
, SuperField			( InSuperField )
, Next					( NULL )
, HashNext				( NULL )
{}
UField::UField( UField* InSuperField )
:	SuperField( InSuperField )
{}
UClass* UField::GetOwnerClass()
{
	guardSlow(UField::GetOwnerClass);
	UObject* Obj;
	for( Obj=this; Obj->GetClass()!=UClass::StaticClass(); Obj=Obj->GetOuter() );
	return (UClass*)Obj;
	unguardSlow;
}
void UField::Bind()
{
	guard(UField::Bind);
	unguard;
}
void UField::PostLoad()
{
	guard(UField::PostLoad);
	Super::PostLoad();
	Bind();
	unguard;
}
//
// Clears a parent that a loaded field cannot have: one of another kind, or one that has the field among its own parents.
//
void UField::CheckSuper( UField*& Super )
{
	guard(UField::CheckSuper);
	CheckReference( *(UObject**)&Super
	,	IsA(UClass   ::StaticClass()) ? UClass   ::StaticClass()
	:	IsA(UState   ::StaticClass()) ? UState   ::StaticClass()
	:	IsA(UFunction::StaticClass()) ? UFunction::StaticClass()
	:	IsA(UStruct  ::StaticClass()) ? UStruct  ::StaticClass()
	:	                                UField   ::StaticClass() );
	for( UField* It=Super; It; It=It->SuperField )
		if( It==this )
			appErrorf( TEXT("%s is damaged: it descends from itself"), GetFullName() );
	unguard;
}
void UField::Serialize( FArchive& Ar )
{
	guard(UField::Serialize);
	Super::Serialize( Ar );

	UField* Parent = SuperField;
	Ar << SuperField << Next;
	if( Ar.IsLoading() && !Ar.IsTrans() && SuperField!=Parent && IsA(UStruct::StaticClass()) )
		appErrorf( TEXT("%s is damaged: it has two parents"), GetFullName() );	// C++ is bound to the one that the file's table names.
	if( Ar.IsLoading() )
	{
		HashNext = NULL;
		if( SuperField )
			CheckSuper( SuperField );
	}

	unguardobj;
}
INT UField::GetPropertiesSize()
{
	return 0;
}
UBOOL UField::MergeBools()
{
	return 1;
}
void UField::AddCppProperty( UProperty* Property )
{
	guard(UField::AddCppProperty);
	appErrorf(TEXT("UField::AddCppProperty"));
	unguard;
}
void UField::Register()
{
	guard(UField::Register);
	Super::Register();
	if( SuperField )
		SuperField->ConditionalRegister();
	unguard;
}
IMPLEMENT_CLASS(UField)

/*-----------------------------------------------------------------------------
	UStruct implementation.
-----------------------------------------------------------------------------*/

//
// Constructors.
//
UStruct::UStruct( ENativeConstructor, INT InSize, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags, UStruct* InSuperStruct )
:	UField			( EC_NativeConstructor, UClass::StaticClass(), InName, InPackageName, InFlags, InSuperStruct )
,	ScriptText		( NULL )
,	Children		( NULL )
,	PropertiesSize	( InSize )
,	Script			()
,	TextPos			( 0 )
,	Line			( 0 )
,	RefLink			( NULL )
,	StructLink		( NULL )
,	PropertyLink	( NULL )
,	ConfigLink	    ( NULL )
,	ConstructorLink	( NULL )
,	FriendlyName	( /*Uninitialized*/ )
{
	// Layout guard: record the native C++ sizeof (InSize) keyed by object pointer, so UStruct::Link can
	// compare it with the size derived from the loaded .u property offsets (a mismatch is fatal). Plain
	// globals (BSS), safe at the static-init time these native constructors run.
	extern UStruct* GLayoutStructs[]; extern INT GLayoutSizes[]; extern INT GLayoutCount;
	if( GLayoutCount < 4096 ) { GLayoutStructs[GLayoutCount]=this; GLayoutSizes[GLayoutCount]=InSize; GLayoutCount++; }
}
UStruct* GLayoutStructs[4096]; INT GLayoutSizes[4096]; INT GLayoutCount=0;
UStruct::UStruct( UStruct* InSuperStruct )
:	UField( InSuperStruct )
,	PropertiesSize( InSuperStruct ? InSuperStruct->GetPropertiesSize() : 0 )
,	FriendlyName( GetFName() )
{}

//
// Add a property.
//
void UStruct::AddCppProperty( UProperty* Property )
{
	guard(UStruct::AddCppProperty);
	Property->Next = Children;
	Children       = Property;
	unguard;
}

//
// Register.
//
void UStruct::Register()
{
	guard(UStruct::Register);
	Super::Register();

	// Friendly name.
	FriendlyName = GetFName();

	unguard;
}

//
// Native placeholders. A few script variables stand in for C++ data that script never
// touches: the object header, the vtable pointer of a secondary C++ base, a private pointer. The retail
// packages declare them as ints -- sized for 32-bit pointers -- so on LP64 the C++ data is larger than
// its script stand-in and every later member would sit at a different offset in C++ than in script.
// Link gives each one the size of its C++ counterpart on this target instead. Sizes come from the C++
// types wherever Core can see them; on every 32-bit target each entry equals the script's own size, so
// nothing changes there. The layout guard below and tools/dev/layout-sweep.gdb verify the result.
//
static INT NativePlaceholderSize( UStruct* Owner, UProperty* Property )
{
	// Every placeholder is an int member of a class; nothing else is looked up. The lookup is by string: a
	// cached FName would be purged by garbage collection when unreferenced and its index reused for another name.
	if( !Cast<UIntProperty>(Property) || !Cast<UClass>(Owner) || !Owner->GetOuter() )
		return 0;
	static const struct { const TCHAR* Package; const TCHAR* Struct; const TCHAR* Property; INT Size; } Placeholders[] =
	{
		// vtable, Index, HashNext, StateFrame, _Linker, _LinkerIndex: everything before Outer.
		{ TEXT("Core"),   TEXT("Object"),          TEXT("ObjectInternal"),     (INT)(sizeof(UObject) - sizeof(UObject*) - sizeof(DWORD) - sizeof(FName) - sizeof(UClass*)) },
		{ TEXT("Core"),   TEXT("Subsystem"),       TEXT("ExecVtbl"),           (INT)sizeof(FExec) },
		{ TEXT("Engine"), TEXT("Console"),         TEXT("vtblOut"),            (INT)sizeof(FOutputDevice) },
		{ TEXT("Engine"), TEXT("Player"),          TEXT("vfOut"),              (INT)sizeof(FOutputDevice) },
		{ TEXT("Engine"), TEXT("Player"),          TEXT("vfExec"),             (INT)sizeof(FExec) },
		{ TEXT("Engine"), TEXT("Canvas"),          TEXT("FramePtr"),           (INT)sizeof(void*) },	// FSceneNode*
		{ TEXT("Engine"), TEXT("Canvas"),          TEXT("RenderPtr"),          (INT)sizeof(void*) },	// URenderBase*
		{ TEXT("Engine"), TEXT("ScriptedTexture"), TEXT("Junk1"),              (INT)sizeof(void*) },	// UTexture* OldSourceTex
		{ TEXT("Engine"), TEXT("ScriptedTexture"), TEXT("Junk2"),              (INT)sizeof(void*) },	// BYTE* LocalSourceBitmap
		{ TEXT("Engine"), TEXT("ScriptedTexture"), TEXT("Junk3"),              (INT)sizeof(void*) },	// TMap<...>* PaletteMap
		{ TEXT("Engine"), TEXT("StatLog"),         TEXT("Context"),            (INT)sizeof(void*) },	// FMD5Context*
		{ TEXT("Engine"), TEXT("StatLogFile"),     TEXT("LogAr"),              (INT)sizeof(void*) },	// FArchive*
		{ TEXT("Editor"), TEXT("EditorEngine"),    TEXT("NotifyVtbl"),         (INT)sizeof(FNotifyHook) },
		{ TEXT("Editor"), TEXT("EditorEngine"),    TEXT("Pad"),                (INT)(4*sizeof(void*) + 4*sizeof(INT)) },	// 4 W* + AutosaveCounter + Pad[3]
		{ TEXT("Editor"), TEXT("EditorEngine"),    TEXT("ConstraintsVtbl"),    (INT)sizeof(void*) },	// FEditorConstraints' vtable
		{ TEXT("Fire"),   TEXT("WaterTexture"),    TEXT("SourceFields"),       (INT)sizeof(void*) },	// BYTE*
		{ TEXT("Fire"),   TEXT("WetTexture"),      TEXT("LocalSourceBitmap"),  (INT)sizeof(void*) },	// BYTE*
		{ TEXT("Fire"),   TEXT("IceTexture"),      TEXT("LocalSource"),        (INT)sizeof(void*) },	// BYTE*
		{ TEXT("IpDrv"),  TEXT("InternetLink"),    TEXT("PrivateResolveInfo"), (INT)sizeof(void*) },	// FResolveInfo*
		{ TEXT("UWeb"),   TEXT("WebResponse"),     TEXT("ReplacementMap"),     (INT)sizeof(TMap<FString,FString>) },
		{ TEXT("UWeb"),   TEXT("WebRequest"),      TEXT("VariableMap"),        (INT)sizeof(TMultiMap<FString,FString>) },
	};
	const TCHAR* StructName = Owner->GetName();
	for( INT i=0; i<ARRAY_COUNT(Placeholders); i++ )
		if
		(	appStricmp( StructName, Placeholders[i].Struct )==0
		&&	appStricmp( Property->GetName(), Placeholders[i].Property )==0
		&&	appStricmp( Owner->GetOuter()->GetName(), Placeholders[i].Package )==0 )
			return Placeholders[i].Size;
	return 0;
}

//
// Link offsets.
//
void UStruct::Link( FArchive& Ar, UBOOL Props )
{
	guard(UStruct::Link);

	// Link the properties.
	guard(LinkProperties);
	if( Props )
	{
		PropertiesSize = 0;
		if( GetInheritanceSuper() )
		{
			Ar.Preload( GetInheritanceSuper() );
			PropertiesSize = Align(GetInheritanceSuper()->GetPropertiesSize(),4);
		}
		// No object is larger than this.
		enum {MAX_MEMBERS=65536, MAX_STRUCT_SIZE=1<<26};
		UProperty* Prev  = NULL;
		INT        Count = 0;
		for( UField* Field=Children; Field; Field=Field->Next )
		{
			if( ++Count>MAX_MEMBERS )
				appErrorf( TEXT("%s is damaged: its members go round in a circle"), GetFullName() );
			Ar.Preload( Field );
			if( Field->GetOuter()!=this )
			{
				if( Ar.IsLoading() )
					appErrorf( TEXT("%s is damaged: it has %s as a member"), GetFullName(), Field->GetFullName() );
				break;
			}
			UProperty* Property = Cast<UProperty>( Field );
			if( Property )
			{
				Property->Link( Ar, Prev );
				if( Property->ArrayDim<0 || (SQWORD)Property->ArrayDim*Property->ElementSize+Property->Offset>MAX_STRUCT_SIZE )
					appErrorf( TEXT("%s is damaged: %i elements of %i bytes"), Property->GetFullName(), Property->ArrayDim, Property->ElementSize );
				INT NativeSize = NativePlaceholderSize( this, Property );
				PropertiesSize = Property->Offset + (NativeSize ? NativeSize : Property->GetSize());
				Prev = Property;
			}
		}
		PropertiesSize = Align(PropertiesSize,4);
		// Layout guard: a native class's C++ sizeof must equal the size derived from the loaded .u property
		// offsets, or the class's members (and any native subclass's) are read from the wrong offsets. Necessary,
		// not sufficient: C++ may place a derived class's members in the base's tail padding, which only a
		// per-property offset comparison (tools/dev/layout-sweep.gdb) sees.
		{
			extern UStruct* GLayoutStructs[]; extern INT GLayoutSizes[]; extern INT GLayoutCount;
			for( INT li=0; li<GLayoutCount; li++ )
				if( GLayoutStructs[li]==this )
				{
					if( GLayoutSizes[li] != PropertiesSize )
					{
						// Fatal: C++ and script read the same object through two layouts, and an object
						// allocated at the script size is smaller than the class C++ writes through. The .u
						// packages are fixed, so a mismatch is a header or the placeholder table
						// (NativePlaceholderSize): tools/dev/layout-sweep.gdb finds the member.
						debugf( NAME_Warning, TEXT("[layout] native %s: C++ sizeof=%i but script layout=%i -- member-offset shift risk"),
							GetName(), GLayoutSizes[li], PropertiesSize );
						appErrorf( TEXT("Native class %s: C++ sizeof=%i but script layout=%i. The C++ header and the package disagree (tools/dev/layout-sweep.gdb names the member)."),
							GetName(), GLayoutSizes[li], PropertiesSize );
					}
					break;
				}
		}
	}
	else
	{
		// Native properties (CPP_PROPERTY, registered in a StaticConstructor): their storage is a C++ member, so
		// linking must not move it. UBoolProperty::Link merges a bool into the previous bool's word as if they were
		// packed script bitfields; a native bool is a whole UBOOL, so its bit mask is restored like its offset.
		UProperty* Prev = NULL;
		for( UField* Field=Children; Field && Field->GetOuter()==this; Field=Field->Next )
		{
			UProperty* Property = Cast<UProperty>( Field );
			if( Property )
			{
				INT SavedOffset = Property->Offset;
				UBoolProperty* Bool = Cast<UBoolProperty>( Property );
				BITFIELD SavedBitMask = Bool ? Bool->BitMask : 0;
				Property->Link( Ar, Prev );
				Property->Offset = SavedOffset;
				if( Bool )
					Bool->BitMask = SavedBitMask;
				Prev = Property;
			}
		}
	}
	unguard;

	// Link the references.
	guard(LinkRefs);
	UObjectProperty** RefLinkPtr = &RefLink;
	for( TFieldIterator<UObjectProperty> ItR(this); ItR; ++ItR,RefLinkPtr=&(*RefLinkPtr)->NextReference )
		*RefLinkPtr = *ItR;
	*RefLinkPtr = NULL;
	unguard;

	// Link the structs.
	guard(LinkStructs);
	UStructProperty** StructLinkPtr = &StructLink;
	for( TFieldIterator<UStructProperty> ItS(this); ItS; ++ItS,StructLinkPtr=&(*StructLinkPtr)->NextStruct )
		*StructLinkPtr = *ItS;
	*StructLinkPtr = NULL;
	unguard;

	// Link the cleanup.
	guard(LinkCleanup);
	TMap<UProperty*,INT> Map;
	UProperty** PropertyLinkPtr    = &PropertyLink;
	UProperty** ConfigLinkPtr      = &ConfigLink;
	UProperty** ConstructorLinkPtr = &ConstructorLink;
	for( TFieldIterator<UProperty> ItC(this); ItC; ++ItC )
	{
		if( (ItC->PropertyFlags & CPF_Net) && ItC->GetOuter()==this && Ar.IsLoading() && !IsStatement(ItC->RepOffset) )
			appErrorf( TEXT("%s is damaged: its condition is not in the code"), ItC->GetFullName() );
		if( (ItC->PropertyFlags & CPF_Net) && !GIsEditor )
		{
			ItC->RepOwner = *ItC;
			FArchive TempAr;
			INT iCode = ItC->RepOffset;
			ItC->GetOwnerClass()->SerializeExpr( iCode, TempAr );
			Map.Set( *ItC, iCode );
			for( TFieldIterator<UProperty> ItD(this); *ItD!=*ItC; ++ItD )
			{
				if( ItD->PropertyFlags & CPF_Net )
				{
					INT* iCodePtr = Map.Find( *ItD );
					check(iCodePtr);
					if
					(	iCode-ItC->RepOffset==*iCodePtr-ItD->RepOffset
					&&	appMemcmp(&ItC->GetOwnerClass()->Script(ItC->RepOffset),&ItD->GetOwnerClass()->Script(ItD->RepOffset),iCode-ItC->RepOffset)==0 )
					{
						ItD->RepOwner = ItC->RepOwner;
					}
				}
			}
		}
		if( ItC->PropertyFlags & CPF_NeedCtorLink )
		{
			*ConstructorLinkPtr = *ItC;
			ConstructorLinkPtr  = &(*ConstructorLinkPtr)->ConstructorLinkNext;
		}
		if( ItC->PropertyFlags & CPF_Config )
		{
			*ConfigLinkPtr = *ItC;
			ConfigLinkPtr  = &(*ConfigLinkPtr)->ConfigLinkNext;
		}
		*PropertyLinkPtr = *ItC;
		PropertyLinkPtr  = &(*PropertyLinkPtr)->PropertyLinkNext;
	}
	*PropertyLinkPtr    = NULL;
	*ConfigLinkPtr      = NULL;
	*ConstructorLinkPtr = NULL;
	unguard;

	unguard;
}

//
// Serialize all of the class's data that belongs in a particular
// bin and resides in Data.
//
void UStruct::SerializeBin( FArchive& Ar, BYTE* Data )
{
	FName PropertyName(NAME_None);
	INT Index=0;
	guard(UStruct::SerializeBin);
	for( TFieldIterator<UProperty> It(this); It; ++It )
	{
		PropertyName = It->GetFName();
		if( It->ShouldSerializeValue(Ar) )
			for( Index=0; Index<It->ArrayDim; Index++ )
				It->SerializeItem( Ar, Data + It->Offset + Index*It->ElementSize );
	}
	unguardf(( TEXT("(%s %s[%i])"), GetFullName(), *PropertyName, Index ));
}
void UStruct::SerializeTaggedProperties( FArchive& Ar, BYTE* Data, UClass* DefaultsClass )
{
	FName PropertyName(NAME_None);
	INT Index=-1;
	guard(UStruct::SerializeTaggedProperties);
	check(Ar.IsLoading() || Ar.IsSaving());

	// Find defaults.
	BYTE* Defaults      = NULL;
	INT   DefaultsCount = 0;
	if( DefaultsClass )
	{
		Defaults      = &DefaultsClass->Defaults(0);
		DefaultsCount =  DefaultsClass->Defaults.Num();
	}

	// Load/save.
#if VF_HASH_VARIABLES
	UClass* C = CastChecked<UClass>(this);
#endif
	if( Ar.IsLoading() )
	{
		// Load all stored properties.
		INT Count=0;
		guard(LoadStream);
		while( 1 )
		{
			FPropertyTag Tag;
			Ar << Tag;
			if( Tag.Name == NAME_None )
				break;
			PropertyName = Tag.Name;
			UProperty* Property=NULL;
#if VF_HASH_VARIABLES
			for( UField* Node=C->VfHash[Tag.Name.GetIndex() & (UField::HASH_COUNT-1)]; Node; Node=Node->HashNext )
				if( Node->GetFName()==Tag.Name )
					{Property = Cast<UProperty>(Node); break;}
#else
			for( Property=PropertyLink; Property; Property=Property->PropertyLinkNext )
				if( Property->GetFName()==Tag.Name )
					break;
#endif
			if( !Property )
			{
				debugf( NAME_Warning, TEXT("Property %s of %s not found"), *Tag.Name, GetFullName() );
			}
			else if( Tag.ArrayIndex<0 || Tag.ArrayIndex>=Property->ArrayDim )
			{
				debugf( NAME_Warning, TEXT("Array bounds in %s of %s: %i/%i"), *Tag.Name, GetName(), Tag.ArrayIndex, Property->ArrayDim );
			}
			else if( Tag.Type==NAME_StringProperty && Property->GetID()==NAME_StrProperty )
			{
				//oldver: Upgrade fixed-length strings to dynamic strings
				TCHAR Temp[255];
				INT Count, MaxCount=Tag.Size ? Tag.Size+1 : ARRAY_COUNT(Temp);
				for( Count=0; Count<MaxCount-1 && !Ar.IsError(); Count++ )
				{
					BYTE ACh=0;
					Ar << ACh;
					if( ACh == 0 )
						break;
					if( Count < (INT)ARRAY_COUNT(Temp)-1 )
						Temp[Count] = FromAnsi(ACh);
				}
				Temp[Min<INT>(Count,ARRAY_COUNT(Temp)-1)] = 0;
				if( Count > (INT)ARRAY_COUNT(Temp)-1 )
					debugf( NAME_Warning, TEXT("%s of %s has %i characters, it was cut"), *Tag.Name, GetName(), Count );
				*(FString*)(Data + Property->Offset + Tag.ArrayIndex * Property->ElementSize ) = Temp;
				continue;
			}
			else if( Tag.Type!=Property->GetID() )
			{
				debugf( NAME_Warning, TEXT("Type mismatch in %s of %s: file %i, class %i"), *Tag.Name, GetName(), Tag.Type, Property->GetID() );
			}
			else if( Tag.Type==NAME_StructProperty && Tag.ItemName!=CastChecked<UStructProperty>(Property)->Struct->GetFName() )
			{
				debugf( NAME_Warning, TEXT("Property %s of %s struct type mismatch %s/%s"), *Tag.Name, GetName(), *Tag.ItemName, CastChecked<UStructProperty>(Property)->Struct->GetName() );
			}
			else if( !Property->ShouldSerializeValue(Ar) )
			{
				if( appStricmp(*Tag.Name,TEXT("XLevel"))!=0 )
					debugf( NAME_Warning, TEXT("Property %s of %s is not serialiable"), *Tag.Name, GetName() );
			}
			else
			{
				// This property is ok.
				Tag.SerializeTaggedProperty( Ar, Property, Data + Property->Offset + Tag.ArrayIndex*Property->ElementSize );
				continue;
			}

			// Skip unknown or bad property.
			if( appStricmp(*Tag.Name,TEXT("XLevel"))!=0 )
				debugf( NAME_Warning, TEXT("Skipping %i bytes of type %i"), Tag.Size, Tag.Type );
			BYTE B;
			for( INT i=0; i<Tag.Size; i++ )
				Ar << B;
		}
		unguardf(( TEXT("(Count %i)"), Count ));
		Count = 0;
	}
	else
	{
		// Save tagged properties.
		guard(SaveStream);
		for( TFieldIterator<UProperty> It(this); It; ++It )
		{
			if( It->ShouldSerializeValue(Ar) )
			{
				PropertyName = It->GetFName();
				for( Index=0; Index<It->ArrayDim; Index++ )
				{
					INT Offset = It->Offset + Index*It->ElementSize;
					if( !It->Matches( Data, (Offset+It->ElementSize<=DefaultsCount) ? Defaults : NULL, Index) )
					{
 						FPropertyTag Tag( Ar, *It, Index, Data + Offset );
						Ar << Tag;
						Tag.SerializeTaggedProperty( Ar, *It, Data + Offset );
					}
				}
			}
		}
		FName Temp(NAME_None);
		Ar << Temp;
		unguard;
	}
	unguardf(( TEXT("(%s[%i])"), *PropertyName, Index ));
}
void UStruct::Destroy()
{
	guard(UStruct::Destroy);
	Script.Empty();
	Super::Destroy();
	unguard;
}
//
// The code that is being loaded. It runs from statement to statement: a jump leads to the start of one, and the last one is
// an end. So nothing runs that was not looked at when it was loaded.
//
struct FLoadedCode
{
	struct FTarget
	{
		INT Place, Token;
	};
	TArray<BYTE>    Starts;	// Per place, whether a statement starts there.
	TArray<FTarget> Targets;// What the code jumps to, and what has to be there, EX_Max for anything.
	INT          Level;		// How many expressions are inside of each other here.
	UBOOL        IsParm;	// Whether the next one is a parameter.
	INT          Faults;	// Wrong lengths of what can be skipped, and bools that are none.
	FLoadedCode* Outer;		// An object that code names can load other code in between.
	static FLoadedCode* Current;
	FLoadedCode( INT Size )
	:	Starts(0), Level(0), IsParm(0), Faults(0), Outer(Current)
	{
		Starts.AddZeroed( Size );
		Current = this;
	}
	~FLoadedCode()
	{
		Current = Outer;
	}
	void AddTarget( INT Place, INT Token=EX_Max )
	{
		FTarget& Target = Targets( Targets.Add() );
		Target.Place = Place;
		Target.Token = Token;
	}
	UBOOL IsWhole( TArray<BYTE>& Script )
	{
		for( INT i=0; i<Targets.Num(); i++ )
		{
			const FTarget& Target = Targets(i);
			if( !Starts.IsValidIndex(Target.Place) || !Starts(Target.Place) || (Target.Token!=EX_Max && Script(Target.Place)!=Target.Token) )
				return 0;
		}
		return !Faults;
	}
};
FLoadedCode* FLoadedCode::Current=NULL;

// The last statement of the code that was loaded last, other than one that does nothing.
static INT GLastStatement=0;

void UStruct::Serialize( FArchive& Ar )
{
	guard(UStruct::Serialize);
	Super::Serialize( Ar );

	// Serialize stuff.
	Ar << ScriptText << Children;
	Ar << FriendlyName;
	check(FriendlyName!=NAME_None);

	// Compiler info.
	Ar << Line << TextPos;

	// Script code.
	INT ScriptSize = Script.Num();
	Ar << ScriptSize;
	if( Ar.IsLoading() )
	{
		if( ScriptSize<0 || (Ar.TotalSize()!=INDEX_NONE && ScriptSize/5>Ar.TotalSize()) )	// In memory it takes up to five times the bytes.
			appErrorf( TEXT("%s is damaged: its code has the size %i"), GetFullName(), ScriptSize );
		Script.Empty( ScriptSize+1 );
		Script.Add( ScriptSize );
		((BYTE*)Script.GetData())[ScriptSize] = EX_EndFunctionParms;	// A native function that C++ calls looks for it.
	}
	INT iCode=0, LastStatement=EX_Nothing;
	if( Ar.IsLoading() )
	{
		FLoadedCode Code( ScriptSize );
		INT iLast=0, Tables=0;
		while( iCode < ScriptSize )
		{
			const INT iStart = iCode;
			const EExprToken Statement = SerializeExpr( iCode, Ar );
			Code.Starts(iStart) = 1;
			if( Statement==EX_LabelTable )
				Tables++;
			else if( Statement!=EX_Nothing )
			{
				LastStatement = Statement;
				iLast         = iStart;
				Code.Faults  += Tables;	// The labels are data, and come last.
			}
		}
		for( INT i=iLast+1; i<ScriptSize; i++ )
			Code.Starts(i) = 0;	// Behind the end there is nothing to run.
		if( !Code.IsWhole(Script) )
			appErrorf( TEXT("%s is damaged: its code leads into the middle of a statement"), GetFullName() );
	}
	else
	{
		while( iCode < ScriptSize )
			SerializeExpr( iCode, Ar );
	}
	if( iCode != ScriptSize )
		appErrorf( TEXT("Script serialization mismatch: Got %i, expected %i"), iCode, ScriptSize );

	// Link the properties.
	if( Ar.IsLoading() )
		Link( Ar, 1 );
	GLastStatement = LastStatement;

	unguardobj;
}

//
// Where the first statement at this place of the code or after it starts. Behind the last one that does something there is none.
//
INT UStruct::NextStatement( INT Offset )
{
	guard(UStruct::NextStatement);
	FArchive Ar;
	INT iCode=0, iFound=INDEX_NONE;
	while( iCode<Script.Num() )
	{
		const INT iStart = iCode;
		const EExprToken Statement = SerializeExpr( iCode, Ar );
		if( Statement==EX_LabelTable )
			break;
		if( iFound==INDEX_NONE && iStart>=Offset )
			iFound = iStart;
		if( iFound!=INDEX_NONE && Statement!=EX_Nothing )
			return iFound;
	}
	return INDEX_NONE;
	unguardobj;
}

//
// Actor reference cleanup.
//
void UStruct::CleanupDestroyed( BYTE* Data )
{
	guard(UStruct::CleanupDestroyed);
	if( GIsEditor )
	{
		// Slow cleanup.
		for( TFieldIterator<UProperty> It(this); It; ++It )
		{
			UProperty* Property = *It;
			if( Property->IsA(UObjectProperty::StaticClass()) )
			{
				// Cleanup object reference.
				UObject** LinkedObjects = (UObject**)(Data + Property->Offset);
				for( INT k=0; k<Property->ArrayDim; k++ )
				{
					if( LinkedObjects[k] )
					{
						check(LinkedObjects[k]->IsValid());
						if( LinkedObjects[k]->IsPendingKill() )
						{
							// Remove this reference.
							LinkedObjects[k]->Modify();
							LinkedObjects[k] = NULL;
						}
					}
				}
			}
			else if( Property->GetClass()==UStructProperty::StaticClass() )
			{
				// Cleanup substructure.
				for( INT k=0; k<Property->ArrayDim; k++ )
					((UStructProperty*)Property)->Struct->CleanupDestroyed( Data + Property->Offset + k*Property->ElementSize );
			}
		}
	}
	else
	{
		// Optimal cleanup.
		for( UObjectProperty* Ref=RefLink; Ref; Ref=Ref->NextReference )
		{
			UObject** LinkedObjects = (UObject**)(Data+Ref->Offset);
			for( INT k=0; k<Ref->ArrayDim; k++ )
			{
				if( LinkedObjects[k] )
				{
					check(LinkedObjects[k]->IsValid());
					if( LinkedObjects[k]->IsPendingKill() )
						LinkedObjects[k] = NULL;
				}
			}
		}
		for( UStructProperty* St=StructLink; St; St=St->NextStruct )
		{
			for( INT k=0; k<St->ArrayDim; k++ )
				St->Struct->CleanupDestroyed( Data + St->Offset + k*St->ElementSize );
		}
	}
	unguardobj;
}

IMPLEMENT_CLASS(UStruct);

/*-----------------------------------------------------------------------------
	UState.
-----------------------------------------------------------------------------*/

UState::UState( UState* InSuperState )
: UStruct( InSuperState )
{}
UState::UState( ENativeConstructor, INT InSize, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags, UState* InSuperState )
:	UStruct			( EC_NativeConstructor, InSize, InName, InPackageName, InFlags, InSuperState )
,	ProbeMask		( 0 )
,	IgnoreMask		( 0 )
,	StateFlags		( 0 )
,	LabelTableOffset( 0 )
{}
void UState::Destroy()
{
	guard(UState::Destroy);
	Super::Destroy();
	unguard;
}
void UState::Serialize( FArchive& Ar )
{
	guard(UState::Serialize);
	Super::Serialize( Ar );

	// Class/State-specific union info.
	Ar << ProbeMask << IgnoreMask;
	Ar << LabelTableOffset << StateFlags;

	// Code of a state ends with a stop.
	if( Ar.IsLoading() && GetClass()==UState::StaticClass() && Script.Num() && GLastStatement!=EX_Stop )
		appErrorf( TEXT("%s is damaged: its code does not end"), GetFullName() );

	// The labels are looked for up to one without a name, and lead into the code. A table that does not is not used.
	if( Ar.IsLoading() )
	{
		FLabelEntry Entry( NAME_Class, 0 );
		for( INT i=LabelTableOffset; LabelTableOffset!=MAXWORD && Entry.Name!=NAME_None; i+=sizeof(Entry) )
		{
			if( i+(INT)sizeof(Entry)<=Script.Num() )
				appMemcpy( &Entry, &Script(i), sizeof(Entry) );
			else
				Entry.iCode = INDEX_NONE;
			if( Entry.Name!=NAME_None && (Entry.iCode<0 || Entry.iCode>=Script.Num()) )
				LabelTableOffset = MAXWORD;
		}
	}

	unguard;
}
void UState::Link( FArchive& Ar, UBOOL Props )
{
	guard(UState::Link);
	Super::Link( Ar, Props );

	// Initialize hash.
	if( GetSuperState() )
		appMemcpy( VfHash, GetSuperState()->VfHash, sizeof(VfHash) );
	else
		appMemzero( VfHash, sizeof(VfHash) );

	// Add all stuff at this node to the hash.
#if VF_HASH_VARIABLES
	for( TFieldIterator<UField> It(this); It && It->GetOuter()==this; ++It )
#else
	for( TFieldIterator<UStruct> It(this); It && It->GetOuter()==this; ++It )
#endif
	{
		INT iHash          = It->GetFName().GetIndex() & (UField::HASH_COUNT-1);
		It->HashNext       = VfHash[iHash];
		VfHash[iHash]      = *It;
	}

	unguard;
}
IMPLEMENT_CLASS(UState);

/*-----------------------------------------------------------------------------
	UClass implementation.
-----------------------------------------------------------------------------*/

//
// Register the native class.
//
void UClass::Register()
{
	guard(UClass::Register);
	Super::Register();

	// Get stashed registration info.
	ClassConfigName = NativeConfigNameStash;
	NativeConfigNameStash = NULL;

	// Init default object.
	Defaults.Empty( GetPropertiesSize() );
	Defaults.Add( GetPropertiesSize() );
	GetDefaultObject()->InitClassDefaultObject( this );

	// Perform static construction.
	if( !GetSuperClass() || GetSuperClass()->ClassStaticConstructor!=ClassStaticConstructor )
		(GetDefaultObject()->*ClassStaticConstructor)();

	// Propagate inhereted flags.
	if( SuperField )
		ClassFlags |= (GetSuperClass()->ClassFlags & CLASS_Inherit);

	// Link the cleanup.
	FArchive ArDummy;
	Link( ArDummy, 0 );

	// Load defaults.
	GetDefaultObject()->LoadConfig();
	GetDefaultObject()->LoadLocalized();

	unguardf(( TEXT("(%s)"), GetName() ));
}

//
// Find the class's native constructor.
//
void UClass::Bind()
{
	guard(UClass::Bind);
	UStruct::Bind();
	check(GIsEditor || GetSuperClass() || this==UObject::StaticClass());
	if( !ClassConstructor && (GetFlags() & RF_Native) )
	{
		// Find the native implementation.
		TCHAR ProcName[256];
		appSprintf( ProcName, TEXT("autoclass%s"), GetNameCPP() );

		// Find export from the DLL.
		UPackage* ClassPackage = GetOuterUPackage();
		UClass** ClassPtr = (UClass**)ClassPackage->GetDllExport( ProcName, 0 );
		if( ClassPtr )
		{
			check(*ClassPtr);
			check(*ClassPtr==this);
			ClassConstructor = (*ClassPtr)->ClassConstructor;
		}
		else if( !GIsEditor )
		{
			appErrorf( TEXT("Can't bind to native class %s"), GetPathName() );
		}
	}
	if( !ClassConstructor && GetSuperClass() )
	{
		// Chase down constructor in parent class.
		GetSuperClass()->Bind();
		ClassConstructor = GetSuperClass()->ClassConstructor;
	}
	check(GIsEditor || ClassConstructor);
	unguardobj;
}

/*-----------------------------------------------------------------------------
	UClass UObject implementation.
-----------------------------------------------------------------------------*/

INT Compare( UField* A, UField* B )
{
	if( !A->GetLinker() || !B->GetLinker() )
		return 0;
#if ENGINE_VERSION<230
	INT Diff = CompareGuids( &A->GetLinker()->Summary.Guid, &B->GetLinker()->Summary.Guid );
	if( Diff )
		return Diff;
#endif
	return A->GetLinkerIndex() - B->GetLinkerIndex();
}

void UClass::Destroy()
{
	guard(UClass::Destroy);

	// Empty arrays.
	//warning: Must be emptied explicitly in order for intrinsic classes
	// to not show memory leakage on exit.
	NetFields.Empty();
	Dependencies.Empty();
	PackageImports.Empty();
	ExitProperties( &Defaults(0), this );
	Defaults.Empty();
	DefaultPropText=TEXT("");

	Super::Destroy();
	unguard;
}
void UClass::PostLoad()
{
	guard(UClass::PostLoad);
	check(ClassWithin);
	Super::PostLoad();

	// Postload super.
	if( GetSuperClass() )
		GetSuperClass()->ConditionalPostLoad();

	unguardobj;
}
void UClass::Link( FArchive& Ar, UBOOL Props )
{
	guard(UClass::Link);
	Super::Link( Ar, Props );
	if( !GIsEditor )
	{
		NetFields.Empty();
#if ENGINE_VERSION<230
		ClassReps.Empty();
		for( TFieldIterator<UField> It(this); It; ++It )
#else
		ClassReps = SuperField ? GetSuperClass()->ClassReps : TArray<FRepRecord>();
		for( TFieldIterator<UField> It(this); It && It->GetOwnerClass()==this; ++It )
#endif
		{
			UProperty* P;
			UFunction* F;
			if( (P=Cast<UProperty>(*It))!=NULL )
			{
				if( P->PropertyFlags&CPF_Net )
				{
					NetFields.AddItem( *It );
					if( P->GetOuter()==this )
					{
						P->RepIndex = ClassReps.Num();
						for( INT i=0; i<P->ArrayDim; i++ )
							new(ClassReps)FRepRecord(P,i);
					}
				}
			}
			else if( (F=Cast<UFunction>(*It))!=NULL )
			{
				if( (F->FunctionFlags&FUNC_Net) && !F->GetSuperFunction() )
					NetFields.AddItem( *It );
			}
		}
		NetFields.Shrink();
		Sort( &NetFields(0), NetFields.Num() );
	}
	unguard;
}
void UClass::Serialize( FArchive& Ar )
{
	guard(UClass::Serialize);
	Super::Serialize( Ar );

	// Variables.
	if( Ar.Ver() <= 61 )//oldver
	{
		INT OldClassRecordSize=0;
		Ar << OldClassRecordSize; 
		SetFlags( RF_Public | RF_Standalone );
	}
	Ar << ClassFlags << ClassGuid;

	// Native-replication guard: UPackageMap::GetClassNetCache skips the script replication conditions of a
	// `nativereplication` class, so only its C++ GetOptimizedRepList sends those properties. Warn at load when
	// the C++ class does not declare CLASS_NativeReplication: the properties would silently never replicate.
	if( Ar.IsLoading() && (ClassFlags & CLASS_NativeReplication) )
	{
		extern UClass* GNativeFlagClasses[]; extern DWORD GNativeFlagValues[]; extern INT GNativeFlagCount;
		INT Found = INDEX_NONE;
		for( INT i=0; i<GNativeFlagCount; i++ )
			if( GNativeFlagClasses[i]==this )
				{ Found = i; break; }
		if( Found==INDEX_NONE )
			debugf( NAME_Warning, TEXT("[netrep] %s is nativereplication in script but has no C++ class -- its properties will not replicate"), GetName() );
		else if( !(GNativeFlagValues[Found] & CLASS_NativeReplication) )
			debugf( NAME_Warning, TEXT("[netrep] %s is nativereplication in script but its C++ has no GetOptimizedRepList -- its properties will not replicate"), GetName() );
	}
	Ar << Dependencies << PackageImports;
	if( Ar.Ver()>=62 )
		Ar << ClassWithin << ClassConfigName;
	else
		ClassConfigName = FName(TEXT("System"));

	// Defaults.
	if( Ar.IsLoading() )
	{
		if( Ar.Ver()>=62 && !ClassWithin )
			appErrorf( TEXT("%s is damaged: it is within no class"), GetFullName() );
		check(GetPropertiesSize()>=sizeof(UObject));
		check(!GetSuperClass() || !(GetSuperClass()->GetFlags()&RF_NeedLoad));
		Defaults.Empty( GetPropertiesSize() );
		Defaults.Add( GetPropertiesSize() );
		GetDefaultObject()->InitClassDefaultObject( this );
		SerializeTaggedProperties( Ar, &Defaults(0), GetSuperClass() );
		GetDefaultObject()->LoadConfig();
		GetDefaultObject()->LoadLocalized();
		ClassUnique = 0;
		if( Ar.Ver()<=61 )//oldver
			ClassWithin = UObject::StaticClass();
	}
	else if( Ar.IsSaving() )
	{
		check(Defaults.Num()==GetPropertiesSize());
		SerializeTaggedProperties( Ar, &Defaults(0), GetSuperClass() );
	}
	else
	{
		check(Defaults.Num()==GetPropertiesSize());
		Defaults.CountBytes( Ar );
		SerializeBin( Ar, &Defaults(0) );
	}
	unguardobj;
}

/*-----------------------------------------------------------------------------
	UClass constructors.
-----------------------------------------------------------------------------*/

//
// Internal constructor.
//
UClass::UClass()
:	ClassWithin( UObject::StaticClass() )
{}

//
// Create a new UClass given its superclass.
//
UClass::UClass( UClass* InBaseClass )
:	UState( InBaseClass )
,	ClassWithin( UObject::StaticClass() )
{
	guard(UClass::UClass);
	if( GetSuperClass() )
	{
		ClassWithin = GetSuperClass()->ClassWithin;
		Defaults = GetSuperClass()->Defaults;
		Bind();		
	}
	unguardobj;
}

//
// UClass autoregistry constructor.
//warning: Called at DLL init time.
//
UClass::UClass
(
	ENativeConstructor,
	DWORD			InSize,
	DWORD			InClassFlags,
	UClass*			InSuperClass,
	UClass*			InWithinClass,
	FGuid			InGuid,
	const TCHAR*	InNameStr,
	const TCHAR*    InPackageName,
	const TCHAR*    InConfigName,
	DWORD			InFlags,
	void			(*InClassConstructor)(void*),
	void			(UObject::*InClassStaticConstructor)()
)
:	UState					( EC_NativeConstructor, InSize, InNameStr, InPackageName, InFlags, InSuperClass!=this ? InSuperClass : NULL )
,	ClassFlags				( InClassFlags | CLASS_Parsed | CLASS_Compiled )
,	ClassUnique				( 0 )
,	ClassGuid				( InGuid )
,	ClassWithin				( InWithinClass )
,	ClassConfigName			()
,	Dependencies			()
,	PackageImports			()
,	Defaults				()
,	NetFields				()
,	ClassConstructor		( InClassConstructor )
,	ClassStaticConstructor	( InClassStaticConstructor )
,	NativeConfigNameStash	( InConfigName )
{
	// Native-replication guard: remember the class flags C++ declared (DECLARE_CLASS), because
	// loading the .u overwrites ClassFlags. See UClass::Serialize.
	extern UClass* GNativeFlagClasses[]; extern DWORD GNativeFlagValues[]; extern INT GNativeFlagCount;
	if( GNativeFlagCount < 4096 ) { GNativeFlagClasses[GNativeFlagCount]=this; GNativeFlagValues[GNativeFlagCount]=InClassFlags; GNativeFlagCount++; }
}
UClass* GNativeFlagClasses[4096]; DWORD GNativeFlagValues[4096]; INT GNativeFlagCount=0;

IMPLEMENT_CLASS(UClass);

/*-----------------------------------------------------------------------------
	FDependency.
-----------------------------------------------------------------------------*/

//
// FDepdendency inlines.
//
FDependency::FDependency()
{}
FDependency::FDependency( UClass* InClass, UBOOL InDeep )
:	Class( InClass )
,	Deep( InDeep )
,	ScriptTextCRC( Class ? Class->GetScriptTextCRC() : 0 )
{}
UBOOL FDependency::IsUpToDate()
{
	guard(FDependency::IsUpToDate);
	check(Class!=NULL);
	return Class->GetScriptTextCRC()==ScriptTextCRC;
	unguard;
}
CORE_API FArchive& operator<<( FArchive& Ar, FDependency& Dep )
{
	return Ar << Dep.Class << Dep.Deep << Dep.ScriptTextCRC;
}

/*-----------------------------------------------------------------------------
	FLabelEntry.
-----------------------------------------------------------------------------*/

FLabelEntry::FLabelEntry( FName InName, INT iInCode )
:	Name	(InName)
,	iCode	(iInCode)
{}
CORE_API FArchive& operator<<( FArchive& Ar, FLabelEntry &Label )
{
	Ar << Label.Name;
	Ar << Label.iCode;
	return Ar;
}

/*-----------------------------------------------------------------------------
	UStruct implementation.
-----------------------------------------------------------------------------*/
#ifdef PLATFORM_DREAMCAST
template<typename T>
static inline void XferAligned( FArchive& Ar, T* Ptr )
{
	BYTE Temp[sizeof(T)] GCC_ALIGN(4);
	if( Ar.IsLoading() )
	{
		Ar << *(T*)Temp;
		__builtin_memcpy( Ptr, Temp, sizeof( T ) );
	}
	else
	{
		__builtin_memcpy( Temp, Ptr, sizeof( T ) );
		Ar << *(T*)Temp;
	}
}
#endif

//
// Serialize the parameters of a function and their end.
//
void UStruct::SerializeParms( INT& iCode, FArchive& Ar )
{
	EExprToken Token;
	do
	{
		if( FLoadedCode::Current && Ar.IsLoading() )
			FLoadedCode::Current->IsParm = 1;
		Token = SerializeExpr( iCode, Ar );
	} while( Token!=EX_EndFunctionParms );
}

//
// Serialize an expression to an archive.
// Returns expression token.
//
EExprToken UStruct::SerializeExpr( INT& iCode, FArchive& Ar )
{
	EExprToken Expr=(EExprToken)0;
	guard(SerializeExpr);

	// An expression inside of an expression takes a piece of the stack; no compiler makes that many.
	enum {MAX_DEPTH=1024};
	static INT Depth=0;
	FLoadedCode* Loaded = Ar.IsLoading() ? FLoadedCode::Current : NULL;
	struct FDeeper
	{
		FLoadedCode* Code;
		FDeeper( FLoadedCode* InCode ) : Code(InCode) {Depth++; if( Code ) Code->Level++;}
		~FDeeper()                                    {Depth--; if( Code ) Code->Level--;}
	} Deeper( Loaded );
	const UBOOL IsParm = Loaded && Loaded->IsParm;
	if( Loaded )
		Loaded->IsParm = 0;
	if( Depth>MAX_DEPTH )
		appErrorf( TEXT("%s is damaged: its code has expressions inside of expressions without end"), GetFullName() );

	// The size of the code comes from the file. What follows it cannot be read if an instruction does not fit in, so this has to end here.
	#define XFER_ROOM(n) {if( iCode<0 || (INT)(n)>Script.Num()-iCode ) appErrorf( TEXT("%s is damaged: its code ends in the middle of an instruction"), GetFullName() );}
	#ifdef PLATFORM_DREAMCAST
	#define XFER(T) {XFER_ROOM(sizeof(T)); XferAligned(Ar, (T*)&Script(iCode)); iCode += sizeof(T);}
	#else
	#define XFER(T) {XFER_ROOM(sizeof(T)); Ar << *(T*)&Script(iCode); iCode += sizeof(T); }
	#endif
	// An object reference: a 4-byte slot holding the object's index (UObject::GetScriptObject), on every
	// pointer width. The archive is handed the object itself -- loading resolves it from the
	// package, saving writes the package's own reference, garbage collection marks it, and a reference-
	// replacing archive may hand back another -- and the slot is rewritten from whatever comes back.
	// C++ takes the object for one of a kind that the instruction says; another one is damage.
	#define XFER_OBJ(TKind) \
	{ \
		XFER_ROOM(sizeof(INT)); \
		UObject* Obj = NULL; \
		if( !Ar.IsLoading() ) \
		{ \
			INT Ref; \
			appMemcpy( &Ref, &Script(iCode), sizeof(Ref) ); \
			Obj = UObject::GetScriptObject( Ref ); \
		} \
		Ar << Obj; \
		if( Obj && Ar.IsLoading() && !Obj->IsA(TKind::StaticClass()) ) \
			appErrorf( TEXT("%s is damaged: its code takes %s for a %s"), GetFullName(), Obj->GetFullName(), TKind::StaticClass()->GetName() ); \
		INT NewRef = UObject::GetScriptRef( Obj ); \
		appMemcpy( &Script(iCode), &NewRef, sizeof(NewRef) ); \
		iCode += sizeof(INT); \
	}

	// A place in the code, and the token that is there.
	#define XFER_TARGET(Token) \
	{ \
		XFER(_WORD); \
		_WORD Target; \
		appMemcpy( &Target, &Script(iCode-sizeof(_WORD)), sizeof(Target) ); \
		if( FLoadedCode::Current && Ar.IsLoading() ) \
			FLoadedCode::Current->AddTarget( Target, Token ); \
	}

	// Get expr token.
	XFER(BYTE);
	Expr = (EExprToken)Script(iCode-1);
	if( Loaded )
	{
		switch( Expr )
		{
			// Only in a list of parameters.
			case EX_EndFunctionParms:
			case EX_Skip:
				Loaded->Faults += !IsParm;
				break;

			// Statements, which are not inside of anything.
			case EX_Return:
			case EX_Switch:
			case EX_Jump:
			case EX_JumpIfNot:
			case EX_Stop:
			case EX_Assert:
			case EX_Case:
			case EX_LabelTable:
			case EX_GotoLabel:
			case EX_Let:
			case EX_LetBool:
			case EX_Iterator:
			case EX_IteratorPop:
			case EX_IteratorNext:
				Loaded->Faults += Loaded->Level>1;
				break;

			default:
				break;
		}
	}
	if( Expr >= EX_MinConversion && Expr < EX_MaxConversion )
	{
		// A type conversion.
		SerializeExpr( iCode, Ar );
	}
	else if( Expr >= EX_FirstNative )
	{
		// Native final function with id 1-127.
		SerializeParms( iCode, Ar );
	}
	else if( Expr >= EX_ExtendedNative )
	{
		// Native final function with id 256-16383. The numbers below are instructions.
		XFER(BYTE);
		const INT iNative = (Expr-EX_ExtendedNative)*256 + Script(iCode-1);
		if( Loaded && (iNative<256 || IsPollFunction(iNative)) )
			Loaded->Faults++;
		SerializeParms( iCode, Ar );
	}
	else switch( Expr )
	{
		case EX_Let:
		case EX_LetBool:
		{
			SerializeExpr( iCode, Ar ); // Variable expr.
			SerializeExpr( iCode, Ar ); // Assignment expr.
			break;
		}
		case EX_Jump:
		{
			XFER_TARGET(EX_Max); // Code offset.
			break;
		}
		case EX_LocalVariable:
		case EX_InstanceVariable:
		case EX_DefaultVariable:
		{
			XFER_OBJ(UProperty);
			break;
		}
		case EX_BoolVariable:
		{
			const INT        iVariable = iCode;
			const EExprToken Variable  = SerializeExpr( iCode, Ar ); // Variable expr.
			if( FLoadedCode::Current && Ar.IsLoading() )
			{
				// It is run with the property that this variable names, whose bit it takes.
				UObject* Property = NULL;
				if( Variable==EX_LocalVariable || Variable==EX_InstanceVariable || Variable==EX_DefaultVariable || Variable==EX_StructMember )
				{
					INT Ref;
					appMemcpy( &Ref, &Script(iVariable+(INT)sizeof(BYTE)), sizeof(Ref) );
					Property = UObject::GetScriptObject( Ref );
				}
				else FLoadedCode::Current->Faults++;
				if( Property && !Property->IsA(UBoolProperty::StaticClass()) )
					FLoadedCode::Current->Faults++;
			}
			break;
		}
		case EX_Nothing:
		case EX_EndFunctionParms:
		case EX_IntZero:
		case EX_IntOne:
		case EX_True:
		case EX_False:
		case EX_NoObject:
		case EX_Self:
		case EX_IteratorPop:
		case EX_Stop:
		case EX_IteratorNext:
		{
			break;
		}
		case EX_EatString:
		{
			SerializeExpr( iCode, Ar ); // String expression.
			break;
		}
		case EX_Return:
		{
			SerializeExpr( iCode, Ar ); // Return expression.
			break;
		}
		case EX_FinalFunction:
		{
			XFER_OBJ(UFunction); // Stack node.
			SerializeParms( iCode, Ar ); // Parms.
			break;
		}
		case EX_VirtualFunction:
		case EX_GlobalFunction:
		{
			XFER(FName); // Virtual function name.
			SerializeParms( iCode, Ar ); // Parms.
			break;
		}
		case EX_NativeParm:
		{
			XFER_OBJ(UProperty);
			break;
		}
		case EX_ClassContext:
		case EX_Context:
		{
			SerializeExpr( iCode, Ar ); // Object expression.
			XFER(_WORD); // Code offset for NULL expressions.
			_WORD W;
			appMemcpy( &W, &Script(iCode-sizeof(_WORD)), sizeof(W) );
			XFER(BYTE); // Zero-fill size if skipped.
			const INT iStart = iCode;
			SerializeExpr( iCode, Ar ); // Context expression.
			if( FLoadedCode::Current && Ar.IsLoading() && iCode!=iStart+W )
				FLoadedCode::Current->Faults++;
			break;
		}
		case EX_ArrayElement:
		case EX_DynArrayElement:
		{
			SerializeExpr( iCode, Ar ); // Index expression.
			SerializeExpr( iCode, Ar ); // Base expression.
			break;
		}
		case EX_New:
		{
			SerializeExpr( iCode, Ar ); // Parent expression.
			SerializeExpr( iCode, Ar ); // Name expression.
			SerializeExpr( iCode, Ar ); // Flags expression.
			SerializeExpr( iCode, Ar ); // Class expression.
			break;
		}
		case EX_IntConst:
		{
			XFER(INT);
			break;
		}
		case EX_FloatConst:
		{
			XFER(FLOAT);
			break;
		}
		case EX_StringConst:
		{
			do XFER(BYTE) while( Script(iCode-1) );
			break;
		}
		case EX_UnicodeStringConst:
		{
			do XFER(_WORD) while( Script(iCode-1) || Script(iCode-2) );
			break;
		}
		case EX_ObjectConst:
		{
			XFER_OBJ(UObject);
			break;
		}
		case EX_NameConst:
		{
			XFER(FName);
			break;
		}
		case EX_RotationConst:
		{
			XFER(INT); XFER(INT); XFER(INT);
			break;
		}
		case EX_VectorConst:
		{
			XFER(FLOAT); XFER(FLOAT); XFER(FLOAT);
			break;
		}
		case EX_ByteConst:
		case EX_IntConstByte:
		{
			XFER(BYTE);
			break;
		}
		case EX_MetaCast:
		{
			XFER_OBJ(UClass);
			SerializeExpr( iCode, Ar );
			break;
		}
		case EX_DynamicCast:
		{
			XFER_OBJ(UClass);
			SerializeExpr( iCode, Ar );
			break;
		}
		case EX_JumpIfNot:
		{
			XFER_TARGET(EX_Max); // Code offset.
			SerializeExpr( iCode, Ar ); // Boolean expr.
			break;
		}
		case EX_Iterator:
		{
			SerializeExpr( iCode, Ar ); // Iterator expr.
			XFER_TARGET(EX_IteratorPop); // Code offset. It goes on behind that byte.
			break;
		}
		case EX_Switch:
		{
			XFER(BYTE); // Value size.
			SerializeExpr( iCode, Ar ); // Switch expr.
			if( FLoadedCode::Current && Ar.IsLoading() )
				FLoadedCode::Current->AddTarget( iCode, EX_Case );	// The cases are looked at one after the other.
			break;
		}
		case EX_Assert:
		{
			XFER(_WORD); // Line number.
			SerializeExpr( iCode, Ar ); // Assert expr.
			break;
		}
		case EX_Case:
		{
			XFER(_WORD); // Code offset.
			// Read it back after the transfer (loading fills it), by copy: the slot is unaligned.
			_WORD W;
			appMemcpy( &W, &Script(iCode-sizeof(_WORD)), sizeof(W) );
			if( W != MAXWORD )
			{
				if( FLoadedCode::Current && Ar.IsLoading() )
					FLoadedCode::Current->AddTarget( W, EX_Case );
				SerializeExpr( iCode, Ar ); // Boolean expr.
			}
			break;
		}
		case EX_LabelTable:
		{
			check((iCode&3)==0);
			for( ; ; )
			{
				FLabelEntry* E = (FLabelEntry*)&Script(iCode);
				XFER(FLabelEntry);
				if( E->Name == NAME_None )
					break;
				if( FLoadedCode::Current && Ar.IsLoading() )
					FLoadedCode::Current->AddTarget( E->iCode );
			}
			break;
		}
		case EX_GotoLabel:
		{
			SerializeExpr( iCode, Ar ); // Label name expr.
			break;
		}
		case EX_Skip:
		{
			XFER(_WORD); // Skip size, with the end of the operator's parameters.
			_WORD W;
			appMemcpy( &W, &Script(iCode-sizeof(_WORD)), sizeof(W) );
			const INT iStart = iCode;
			SerializeExpr( iCode, Ar ); // Expression to possibly skip.
			if( FLoadedCode::Current && Ar.IsLoading() && iCode+1!=iStart+W )
				FLoadedCode::Current->Faults++;
			break;
		}
		case EX_StructCmpEq:
		case EX_StructCmpNe:
		{
			XFER_OBJ(UStruct); // Struct.
			SerializeExpr( iCode, Ar ); // Left expr.
			SerializeExpr( iCode, Ar ); // Right expr.
			break;
		}
		case EX_StructMember:
		{
			XFER_OBJ(UProperty); // Property.
			SerializeExpr( iCode, Ar ); // Inner expr.
			break;
		}
		default:
		{
			// This should never occur.
			appErrorf( TEXT("Bad expr token %02x"), Expr );
			break;
		}
	}
	return Expr;
	#undef XFER_TARGET
	#undef XFER_OBJ
	#undef XFER
	unguardf(( TEXT("(%02X)"), Expr ));
}

void UStruct::PostLoad()
{
	guard(UStruct::PostLoad);
	Super::PostLoad();
	unguard;
}

/*-----------------------------------------------------------------------------
	UFunction.
-----------------------------------------------------------------------------*/

UFunction::UFunction( UFunction* InSuperFunction )
: UStruct( InSuperFunction )
{}
void UFunction::Serialize( FArchive& Ar )
{
	guard(UFunction::Serialize);
	Super::Serialize( Ar );

	// Function info.
	if( Ar.Ver()<=63 )
		Ar << ParmsSize;//oldver
	Ar << iNative;
	if( Ar.Ver()<=63 )
		Ar << NumParms;//oldver
	Ar << OperPrecedence;
	if( Ar.Ver()<=63 )
		Ar << ReturnValueOffset;//oldver
	Ar << FunctionFlags;

	// Replication info.
	if( FunctionFlags & FUNC_Net )
		Ar << RepOffset;

	// Precomputation.
	if( Ar.IsLoading() )
	{
		NumParms          = 0;
		ParmsSize         = 0;
		ReturnValueOffset = MAXWORD;
		// Code of a function ends with a return.
		if( !(FunctionFlags & FUNC_Native) && GLastStatement!=EX_Return )
			appErrorf( TEXT("%s is damaged: its code does not end"), GetFullName() );

		// Its members are variables, the parameters first.
		for( UField* Field=Children; Field; Field=Field->Next )
			if( !Field->IsA(UProperty::StaticClass()) )
				appErrorf( TEXT("%s is damaged: it has %s as a variable"), GetFullName(), Field->GetFullName() );

		// The parameters are counted in 16 bits, and all variables are on the stack.
		enum {MAX_LOCALS=1<<20};
		if( PropertiesSize>MAX_LOCALS )
			appErrorf( TEXT("%s is damaged: its variables take %i bytes"), GetFullName(), PropertiesSize );
		for( UProperty* Property=Cast<UProperty>(Children); Property && (Property->PropertyFlags & CPF_Parm); Property=Cast<UProperty>(Property->Next) )
		{
			if( Property->Offset+Property->GetSize()>=MAXWORD )
				appErrorf( TEXT("%s is damaged: its parameters take %i bytes"), GetFullName(), Property->Offset+Property->GetSize() );
			NumParms++;
			ParmsSize = Property->Offset + Property->GetSize();
			if( Property->PropertyFlags & CPF_ReturnParm )
				ReturnValueOffset = Property->Offset;
		}

		// A result that nobody wants, and the parameters of a native function that is called over the network, have this much room.
		if( (ReturnValueOffset!=MAXWORD && ParmsSize-ReturnValueOffset>MAX_SCRIPT_BUFFER) || ((FunctionFlags & FUNC_Net) && (FunctionFlags & FUNC_Native) && ParmsSize>MAX_SCRIPT_BUFFER) )
			appErrorf( TEXT("%s is damaged: its result or its parameters take %i bytes"), GetFullName(), ParmsSize );
	}

	unguard;
}
void UFunction::PostLoad()
{
	guard(UFunction::PostLoad);
	Super::PostLoad();

	// The condition for a call that goes over the network is a statement of the class's code. A function that replaces
	// another one goes by that one's.
	if( (FunctionFlags & FUNC_Net) && !GetSuperFunction() && !(GetOwnerClass() && GetOwnerClass()->IsStatement(RepOffset)) )
		appErrorf( TEXT("%s is damaged: its condition is not in the code"), GetFullName() );
	unguard;
}
UProperty* UFunction::GetReturnProperty()
{
	guard(UFunction::GetReturnProperty);
	for( TFieldIterator<UProperty> It(this); It && (It->PropertyFlags & CPF_Parm); ++It )
		if( It->PropertyFlags & CPF_ReturnParm )
			return *It;
	return NULL;
	unguard;
}
void UFunction::Bind()
{
	guard(UFunction::Bind);
	if( !(FunctionFlags & FUNC_Native) )
	{
		// Use UnrealScript processing function.
		check(iNative==0);
		Func = &UObject::ProcessInternal;
		// A listed script function that is exactly the listed one runs as C++ instead (UnScriptOverride.cpp).
		BindScriptOverride( this );
	}
	else if( iNative != 0 )
	{
		// Find hardcoded native.
		// The low numbers are instructions, and no functions.
		check(iNative<EX_Max);
		check(GNatives[iNative]!=0);
		const UBOOL IsFunction = iNative>=EX_FirstNative || (iNative>=EX_MinConversion && iNative<EX_MaxConversion);
		Func = IsFunction && !IsPollFunction(iNative) ? GNatives[iNative] : (Native)&UObject::execUndefined;
	}
	else
	{
		// Find dynamic native.
		TCHAR Proc[256];
		appSprintf( Proc, TEXT("int%sexec%s"), GetOwnerClass()->GetNameCPP(), GetName() );
		UPackage* ClassPackage = GetOwnerClass()->GetOuterUPackage();
		Native* Ptr = (Native*)ClassPackage->GetDllExport( Proc, 1 );
		if( Ptr )
			Func = *Ptr;
	}
	unguard;
}
void UFunction::Link( FArchive& Ar, UBOOL Props )
{
	guard(UFunction::Link);
	Super::Link( Ar, Props );
	unguard;
}
IMPLEMENT_CLASS(UFunction);

/*-----------------------------------------------------------------------------
	UConst.
-----------------------------------------------------------------------------*/

UConst::UConst( UConst* InSuperConst, const TCHAR* InValue )
:	UField( InSuperConst )
,	Value( InValue )
{}
void UConst::Serialize( FArchive& Ar )
{
	guard(UConst::Serialize);
	Super::Serialize( Ar );
	Ar << Value;
	unguard;
}
IMPLEMENT_CLASS(UConst);

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
