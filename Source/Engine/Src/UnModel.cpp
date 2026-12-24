/*=============================================================================
	UnModel.cpp: Unreal model functions
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

#include "EnginePrivate.h"

/*-----------------------------------------------------------------------------
	Struct serializers.
-----------------------------------------------------------------------------*/

ENGINE_API FArchive& operator<<( FArchive& Ar, FBspSurf& Surf )
{
	guard(FBspSurf<<);
	Ar << Surf.Texture;
	Ar << Surf.PolyFlags;
#ifdef PLATFORM_DREAMCAST
	INT pBase = 0, vNormal = 0, vTextureU = 0, vTextureV = 0, iLightMap = 0, iBrushPoly = 0;
	if( Ar.IsSaving() )
	{
		pBase = (INT)Surf.pBase;
		vNormal = (INT)Surf.vNormal;
		vTextureU = (INT)Surf.vTextureU;
		vTextureV = (INT)Surf.vTextureV;
		iLightMap = (INT)Surf.iLightMap;
		iBrushPoly = (INT)Surf.iBrushPoly;
	}
	Ar << AR_INDEX(pBase) << AR_INDEX(vNormal);
	Ar << AR_INDEX(vTextureU) << AR_INDEX(vTextureV);
	Ar << AR_INDEX(iLightMap) << AR_INDEX(iBrushPoly);
	if( Ar.IsLoading() )
	{
		Surf.pBase = (SWORD)pBase;
		Surf.vNormal = (SWORD)vNormal;
		Surf.vTextureU = (SWORD)vTextureU;
		Surf.vTextureV = (SWORD)vTextureV;
		Surf.iLightMap = (SWORD)iLightMap;
		Surf.iBrushPoly = (SWORD)iBrushPoly;
	}
#else
	Ar << AR_INDEX(Surf.pBase) << AR_INDEX(Surf.vNormal);
	Ar << AR_INDEX(Surf.vTextureU) << AR_INDEX(Surf.vTextureV);
	Ar << AR_INDEX(Surf.iLightMap) << AR_INDEX(Surf.iBrushPoly);
#endif
	Ar << Surf.PanU << Surf.PanV;
	Ar << Surf.Actor;
	if( Ar.IsLoading() )
		Surf.PolyFlags &= ~PF_Transient;
#ifndef NODECALS
	if( !Ar.IsLoading() && !Ar.IsSaving() )
		Ar << Surf.Decals;
#endif
	return Ar;
	unguard;
}

ENGINE_API FArchive& operator<<( FArchive& Ar, FPoly& Poly )
{
	guard(FPoly<<);
	Ar << AR_INDEX(Poly.NumVertices);
	Ar << Poly.Base << Poly.Normal << Poly.TextureU << Poly.TextureV;
	for( INT i=0; i<Poly.NumVertices && !Ar.IsError(); i++ )
	{
		// The number comes from the file, there may be more than fit in.
		FVector Extra(0,0,0);
		Ar << (i<FPoly::MAX_VERTICES ? Poly.Vertex[i] : Extra);
	}
	if( Ar.IsLoading() && (Poly.NumVertices<0 || Poly.NumVertices>FPoly::MAX_VERTICES) )
	{
		debugf( NAME_Warning, TEXT("A polygon with %i vertices, the limit is %i"), Poly.NumVertices, (INT)FPoly::MAX_VERTICES );
		Poly.NumVertices = Clamp<INT>( Poly.NumVertices, 0, FPoly::MAX_VERTICES );
	}
	Ar << Poly.PolyFlags;
	Ar << Poly.Actor << Poly.Texture << Poly.ItemName;
	Ar << AR_INDEX(Poly.iLink) << AR_INDEX(Poly.iBrushPoly) << Poly.PanU << Poly.PanV;
	if( Ar.IsLoading() )
		Poly.PolyFlags &= ~PF_Transient;
	return Ar;
	unguard;
}

ENGINE_API FArchive& operator<<( FArchive& Ar, FBspNode& N )
{
#ifdef PLATFORM_DREAMCAST
	guard(FBspNode<<);
	Ar << N.Plane << N.ZoneMask << N.NodeFlags << AR_INDEX(N.iVertPool);
	INT iSurf = 0, iChild0 = 0, iChild1 = 0, iChild2 = 0, iCollisionBound = 0, iRenderBound = 0;
	if( Ar.IsSaving() )
	{
		iSurf = (INT)N.iSurf;
		iChild0 = (INT)N.iChild[0];
		iChild1 = (INT)N.iChild[1];
		iChild2 = (INT)N.iChild[2];
		iCollisionBound = (INT)N.iCollisionBound;
		iRenderBound = (INT)N.iRenderBound;
	}
	Ar << AR_INDEX(iSurf) << AR_INDEX(iChild0) << AR_INDEX(iChild1) << AR_INDEX(iChild2);
	Ar << AR_INDEX(iCollisionBound) << AR_INDEX(iRenderBound);
	if( Ar.IsLoading() )
	{
		N.iSurf = (SWORD)iSurf;
		N.iChild[0] = (SWORD)iChild0;
		N.iChild[1] = (SWORD)iChild1;
		N.iChild[2] = (SWORD)iChild2;
		N.iCollisionBound = (SWORD)iCollisionBound;
		N.iRenderBound = (SWORD)iRenderBound;
	}
	Ar << N.iZone[0] << N.iZone[1];
	Ar << N.NumVertices;
	if( Ar.IsLoading() && N.NumVertices>FBspNode::MAX_NODE_VERTICES )
	{
		// The renderer has room for so many and those that clipping adds.
		debugf( NAME_Warning, TEXT("A BSP node with %i vertices, the limit is %i"), (INT)N.NumVertices, (INT)FBspNode::MAX_NODE_VERTICES );
		N.NumVertices = FBspNode::MAX_NODE_VERTICES;
	}
	// iLeaf was serialized directly as INT in original, now SWORD - convert to INT for serialization
	INT iLeaf0 = 0, iLeaf1 = 0;
	if( Ar.IsSaving() )
	{
		iLeaf0 = (INT)N.iLeaf[0];
		iLeaf1 = (INT)N.iLeaf[1];
	}
	Ar << iLeaf0 << iLeaf1;
	if( Ar.IsLoading() )
	{
		N.iLeaf[0] = (SWORD)iLeaf0;
		N.iLeaf[1] = (SWORD)iLeaf1;
	}
	if( Ar.IsLoading() )
		N.NodeFlags &= ~(NF_IsNew|NF_IsFront|NF_IsBack);
	return Ar;
	unguard;
#else
	guard(FBspNode<<);
	Ar << N.Plane << N.ZoneMask << N.NodeFlags << AR_INDEX(N.iVertPool) << AR_INDEX(N.iSurf);
	Ar << AR_INDEX(N.iChild[0]) << AR_INDEX(N.iChild[1]) << AR_INDEX(N.iChild[2]);
	Ar << AR_INDEX(N.iCollisionBound) << AR_INDEX(N.iRenderBound);
	Ar << N.iZone[0] << N.iZone[1];
	Ar << N.NumVertices;
	if( Ar.IsLoading() && N.NumVertices>FBspNode::MAX_NODE_VERTICES )
	{
		// The renderer has room for so many and those that clipping adds.
		debugf( NAME_Warning, TEXT("A BSP node with %i vertices, the limit is %i"), (INT)N.NumVertices, (INT)FBspNode::MAX_NODE_VERTICES );
		N.NumVertices = FBspNode::MAX_NODE_VERTICES;
	}
	Ar << N.iLeaf[0] << N.iLeaf[1];
	if( Ar.IsLoading() )
		N.NodeFlags &= ~(NF_IsNew|NF_IsFront|NF_IsBack);
	return Ar;
	unguard;
#endif
}

/*---------------------------------------------------------------------------------------
	Old database implementations.
---------------------------------------------------------------------------------------*/

class ENGINE_API UBspNodes : public UObject
{
	DECLARE_CLASS(UBspNodes,UObject,CLASS_RuntimeStatic)
	TTransArray<FBspNode> Element;
	INT _NumZones;
	FZoneProperties	_Zones[FBspNode::MAX_ZONES];
	UBspNodes()
	: Element( this )
	{
		guard(UBspNodes::UBspNodes);
		_NumZones = 0;
		for( INT i=0; i<FBspNode::MAX_ZONES; i++ )
		{
			_Zones[i].ZoneActor    = NULL;
			_Zones[i].Connectivity = ((QWORD)1)<<i;
			_Zones[i].Visibility   = ~(QWORD)0;
		}	
		unguard;
	}
	void Serialize( FArchive& Ar )
	{
		guard(UBspNodes::Serialize);
		Super::Serialize(Ar);
		if( Ar.IsLoading() )
		{
			INT DbNum=Element.Num(), DbMax=DbNum;
			Ar << DbNum << DbMax;
			DbNum = Ar.CheckedCount( DbNum, sizeof(FBspNode) );
			Element.Empty( DbNum );
			Element.AddZeroed( DbNum );
			for( INT i=0; i<Element.Num(); i++ )
				Ar << Element(i);
			Ar << AR_INDEX(_NumZones);
			if( _NumZones<0 || _NumZones>FBspNode::MAX_ZONES )
				appErrorf( TEXT("%s is damaged: it has %i zones"), GetFullName(), _NumZones );
			for( INT i=0; i<_NumZones; i++ )
				Ar << _Zones[i];
		}
		unguardobj;
	}
};
IMPLEMENT_CLASS(UBspNodes);

class ENGINE_API UBspSurfs : public UObject
{
	DECLARE_CLASS(UBspSurfs,UObject,CLASS_RuntimeStatic)
	TArray<FBspSurf> Element;
	void Serialize( FArchive& Ar )
	{
		guard(FBspSurfs::Serialize);
		Super::Serialize( Ar );
		if( Ar.IsLoading() )
		{
			INT DbNum=0, DbMax=0;
			Ar << DbNum << DbMax;
			DbNum = Ar.CheckedCount( DbNum, sizeof(FBspSurf) );
			Element.Empty( DbNum );
			Element.AddZeroed( DbNum );
			for( INT i=0; i<Element.Num(); i++ )
				Ar << Element(i);
		}
		unguard;
	}
};
IMPLEMENT_CLASS(UBspSurfs);

class ENGINE_API UVectors : public UObject
{
	DECLARE_CLASS(UVectors,UObject,CLASS_RuntimeStatic)
	TArray<FVector> Element;
	void Serialize( FArchive& Ar )
	{
		guard(UVectors::Serialize);
		Super::Serialize( Ar );
		if( Ar.IsLoading() )
		{
			INT DbNum=Element.Num(), DbMax=DbNum;
			Ar << DbNum << DbMax;
			DbNum = Ar.CheckedCount( DbNum, sizeof(FVector) );
			Element.Empty( DbNum );
			Element.Add( DbNum );
			for( INT i=0; i<Element.Num(); i++ )
				Ar << Element(i);
		}
		unguard;
	}
};
IMPLEMENT_CLASS(UVectors);

class ENGINE_API UVerts : public UObject
{
	DECLARE_CLASS(UVerts,UObject,CLASS_RuntimeStatic)
	TArray<FVert> Element;
	INT NumSharedSides;
	void Serialize( FArchive& Ar )
	{
		guard(UVerts::Serialize);
		Super::Serialize( Ar );
		if( Ar.IsLoading() )
		{
			Element.CountBytes( Ar );
			INT DbNum=Element.Num(), DbMax=DbNum;
			Ar << DbNum << DbMax;
			DbNum = Ar.CheckedCount( DbNum, sizeof(FVert) );
			Element.Empty( DbNum );
			Element.Add( DbNum );
			for( INT i=0; i<Element.Num(); i++ )
				Ar << Element(i);
		}
		Ar << AR_INDEX(NumSharedSides);
		unguardobj;
	}
};
IMPLEMENT_CLASS(UVerts);

/*---------------------------------------------------------------------------------------
	UModel object implementation.
---------------------------------------------------------------------------------------*/

void UModel::Serialize( FArchive& Ar )
{
	guard(UModel::Serialize);
	Super::Serialize( Ar );

	//oldver
	UBspSurfs* _Surfs   = NULL;
	UVectors*  _Vectors = NULL;
	UVectors*  _Points  = NULL;
	UVerts*    _Verts   = NULL;
	UBspNodes* _Nodes   = NULL;
	if( Ar.Ver()<=61 )
	{
		Ar << _Vectors << _Points << _Nodes << _Surfs << _Verts;
	}
	else
	{
		Ar << Vectors << Points << Nodes << Surfs << Verts << NumSharedSides << NumZones;
		for( INT i=0; i<NumZones && !Ar.IsError(); i++ )
		{
			// The number comes from the file, there may be more than fit in.
			FZoneProperties Extra;
			Ar << (i<FBspNode::MAX_ZONES ? Zones[i] : Extra);
		}
		if( Ar.IsLoading() && (NumZones<0 || NumZones>FBspNode::MAX_ZONES) )
		{
			debugf( NAME_Warning, TEXT("%s has %i zones, the limit is %i"), GetFullName(), NumZones, (INT)FBspNode::MAX_ZONES );
			NumZones = Clamp<INT>( NumZones, 0, FBspNode::MAX_ZONES );
		}
	}
	Ar << Polys;
	if( _Vectors )
	{
		Ar.Preload( _Vectors );
		ExchangeArray( _Vectors->Element, Vectors );
	}
	if( _Points )
	{
		Ar.Preload( _Points );
		ExchangeArray( _Points->Element, Points );
	}
	if( _Surfs )
	{
		Ar.Preload( _Surfs );
		ExchangeArray( _Surfs->Element, Surfs );
	}
	if( _Verts )
	{
		Ar.Preload( _Verts );
		ExchangeArray( _Verts->Element, Verts );
		NumSharedSides = _Verts->NumSharedSides;
	}
	if( _Nodes )
	{
		Ar.Preload( _Nodes );
		ExchangeArray( _Nodes->Element, Nodes );
		NumZones = _Nodes->_NumZones;
		for( INT i=0; i<NumZones; i++ )
			Zones[i] = _Nodes->_Zones[i];
	}
	if( Polys && !Ar.IsTrans() )
	{
		Ar.Preload( Polys );
	}

	Ar << LightMap << LightBits << Bounds << LeafHulls << Leaves << Lights;
	if( Ar.Ver()<=61 )//oldver
	{
		UObject* Tmp=NULL;
		Ar << Tmp << Tmp;
	}
	Ar << RootOutside << Linked;
	if( Ar.IsLoading() )
		CheckLoaded();

	unguard;
}
void UModel::PostLoad()
{
	guard(UModel::PostLoad);
	for( INT i=0; i<Nodes.Num(); i++ )
		Surfs(Nodes(i).iSurf).Nodes.AddItem(i);	// CheckLoaded has seen to it that it exists
	Super::PostLoad();
	unguard;
}

//
// Repair the numbers of a loaded model. Most are indices into its arrays, and whatever traces, draws or moves things uses
// them without a look; so each is looked at once, here. What leads nowhere is cut off.
//
void UModel::CheckLoaded()
{
	guard(UModel::CheckLoaded);
	enum {MAX_DEPTH=1024, MAX_COPLANARS=4096, MIN_LIGHTMAP=2, MAX_LIGHTMAP=256};
	enum {FIX_Zone, FIX_Light, FIX_LightMap, FIX_Surf, FIX_Vert, FIX_Node, FIX_Hull, FIX_Tree, FIX_MAX};
	static const TCHAR* const Kinds[FIX_MAX] = { TEXT("zones"), TEXT("lists of lights"), TEXT("light maps"), TEXT("surfaces"), TEXT("vertices"), TEXT("nodes"), TEXT("hulls"), TEXT("branches") };
	INT Repaired[FIX_MAX]={0};

	// An index that is in an array of Num elements, or else is something harmless.
	auto Limit = [&Repaired]( INT Kind, auto& Index, INT Num, INT Else )
	{
		if( Index!=Else && (Index<0 || Index>=Num) )
		{
			Index = Else;
			Repaired[Kind]++;
		}
	};

	// Zones.
	{for( INT i=0; i<FBspNode::MAX_ZONES; i++ )
	{
		if( Zones[i].ZoneActor && !((UObject*)Zones[i].ZoneActor)->IsA(AZoneInfo::StaticClass()) )
		{
			Zones[i].ZoneActor = NULL;
			Repaired[FIX_Zone]++;
		}
	}}

	// Lists of lights end with NULL.
	if( Lights.Num() && Lights.Last() )
	{
		Lights.AddItem( NULL );
		Repaired[FIX_Light]++;
	}
	{for( INT i=0; i<Leaves.Num(); i++ )
	{
		Limit( FIX_Light, Leaves(i).iPermeating, Lights.Num(), INDEX_NONE );
		Limit( FIX_Light, Leaves(i).iVolumetric, Lights.Num(), INDEX_NONE );
	}}

	// Light maps: each has a bit per texel for each of its lights.
	{for( INT i=0; i<LightMap.Num(); i++ )
	{
		FLightMapIndex& Index = LightMap(i);
		if( Index.UClamp<MIN_LIGHTMAP || Index.UClamp>MAX_LIGHTMAP || Index.VClamp<MIN_LIGHTMAP || Index.VClamp>MAX_LIGHTMAP )
		{
			Index.UClamp       = Index.VClamp = MIN_LIGHTMAP;
			Index.iLightActors = INDEX_NONE;
			Repaired[FIX_LightMap]++;
		}
		Limit( FIX_LightMap, Index.iLightActors, Lights.Num(), INDEX_NONE );
		SQWORD Needed=0;
		if( Index.iLightActors!=INDEX_NONE )
			for( INT j=Index.iLightActors; Lights(j); j++ )
				Needed += ((Index.UClamp+7)>>3) * Index.VClamp;
		if( Needed && (Index.DataOffset<0 || Index.DataOffset+Needed>LightBits.Num()) )
		{
			Index.iLightActors = INDEX_NONE;
			Repaired[FIX_LightMap]++;
		}
		if( Index.iLightActors==INDEX_NONE && (Index.DataOffset<0 || Index.DataOffset>LightBits.Num()) )
			Index.DataOffset = 0;
	}}

	// Surfaces.
	if( (Nodes.Num() || Surfs.Num()) && (!Surfs.Num() || !Vectors.Num() || !Points.Num()) )
	{
		debugf( NAME_Warning, TEXT("%s has %i nodes, %i surfaces, %i vectors and %i points: emptied"), GetFullName(), Nodes.Num(), Surfs.Num(), Vectors.Num(), Points.Num() );
		EmptyModel( 1, 0 );
		return;
	}
	{for( INT i=0; i<Surfs.Num(); i++ )
	{
		FBspSurf& Surf = Surfs(i);
		Limit( FIX_Surf, Surf.pBase,     Points  .Num(), 0          );
		Limit( FIX_Surf, Surf.vNormal,   Vectors .Num(), 0          );
		Limit( FIX_Surf, Surf.vTextureU, Vectors .Num(), 0          );
		Limit( FIX_Surf, Surf.vTextureV, Vectors .Num(), 0          );
		Limit( FIX_Surf, Surf.iLightMap, LightMap.Num(), INDEX_NONE );
	}}

	// Nodes. Of the vertices only those of a node count: the pool of a map has others, with numbers of an earlier build.
	{for( INT i=0; i<Nodes.Num(); i++ )
	{
		FBspNode& Node = Nodes(i);
		if( Node.NumVertices && (Node.NumVertices>FBspNode::MAX_NODE_VERTICES || Node.iVertPool<0 || Node.iVertPool>Verts.Num()-Node.NumVertices) )
		{
			Node.NumVertices = 0;
			Repaired[FIX_Node]++;
		}
		if( Node.NumVertices==0 && (Node.iVertPool<0 || Node.iVertPool>Verts.Num()) )
			Node.iVertPool = 0;
		for( INT j=0; j<Node.NumVertices; j++ )
			Limit( FIX_Vert, Verts(Node.iVertPool+j).pVertex, Points.Num(), 0 );
		if( !Surfs.IsValidIndex(Node.iSurf) )
		{
			Node.iSurf       = 0;
			Node.NumVertices = 0;
			Repaired[FIX_Node]++;
		}
		Limit( FIX_Node, Node.iFront,       Nodes .Num(), INDEX_NONE );
		Limit( FIX_Node, Node.iBack,        Nodes .Num(), INDEX_NONE );
		Limit( FIX_Node, Node.iPlane,       Nodes .Num(), INDEX_NONE );
		Limit( FIX_Node, Node.iRenderBound, Bounds.Num(), INDEX_NONE );
		Limit( FIX_Node, Node.iLeaf[0],     Leaves.Num(), INDEX_NONE );
		Limit( FIX_Node, Node.iLeaf[1],     Leaves.Num(), INDEX_NONE );
		for( INT j=0; j<2; j++ )
		{
			if( Node.iZone[j]>=FBspNode::MAX_ZONES )
			{
				Node.iZone[j] = 0;
				Repaired[FIX_Node]++;
			}
		}

		// A collision hull: up to 64 nodes, INDEX_NONE, and the six sides of its box.
		Limit( FIX_Hull, Node.iCollisionBound, LeafHulls.Num(), INDEX_NONE );
		if( Node.iCollisionBound!=INDEX_NONE )
		{
			INT j=Node.iCollisionBound, Count=0;
			while( j<LeafHulls.Num() && Count<64 && LeafHulls(j)!=INDEX_NONE && Nodes.IsValidIndex(LeafHulls(j) & ~0x40000000) )
				j++, Count++;
			if( j>=LeafHulls.Num()-6 || (Count<64 && LeafHulls(j)!=INDEX_NONE) )
			{
				Node.iCollisionBound = INDEX_NONE;
				Repaired[FIX_Hull]++;
			}
		}
	}}

	// The nodes are a tree: every node has one place in it, or none, and no way down is so long that following it would
	// use up the stack.
	if( Nodes.Num() )
	{
		TArray<BYTE> Placed;
		Placed.AddZeroed( Nodes.Num() );
		struct FVisit {INT iNode, Depth;};
		TArray<FVisit> Visits;
		FVisit Root = {0,0};
		Visits.AddItem( Root );
		Placed(0) = 1;
		while( Visits.Num() )
		{
			const FVisit Visit = Visits.Pop();
			decltype(FBspNode::iPlane)* Links[2] = { &Nodes(Visit.iNode).iFront, &Nodes(Visit.iNode).iBack };
			for( INT i=0; i<2; i++ )
			{
				if( *Links[i]!=INDEX_NONE )
				{
					if( Placed(*Links[i]) || Visit.Depth>=MAX_DEPTH )
					{
						*Links[i] = INDEX_NONE;
						Repaired[FIX_Tree]++;
						continue;
					}
					Placed(*Links[i]) = 1;
					FVisit Next = {*Links[i],Visit.Depth+1};
					Visits.AddItem( Next );
				}
			}
			INT Coplanars=0;
			for( decltype(FBspNode::iPlane)* Link=&Nodes(Visit.iNode).iPlane; *Link!=INDEX_NONE; Link=&Nodes(*Link).iPlane )
			{
				if( Placed(*Link) || ++Coplanars>MAX_COPLANARS )
				{
					*Link = INDEX_NONE;
					Repaired[FIX_Tree]++;
					break;
				}
				Placed(*Link) = 1;
			}
		}
	}

	FString Report;
	for( INT i=0; i<FIX_MAX; i++ )
		if( Repaired[i] )
			Report += FString::Printf( TEXT(" %i %s"), Repaired[i], Kinds[i] );
	if( Report.Len() )
		debugf( NAME_Warning, TEXT("%s led to things that it does not have, repaired:%s"), GetFullName(), *Report );
	unguardobj;
}
void UModel::ModifySurf( INT Index, INT UpdateMaster )
{
	guard(UModel::ModifySurf);

	Surfs.ModifyItem( Index );
	FBspSurf& Surf = Surfs(Index);
	if( UpdateMaster && Surf.Actor )
		Surf.Actor->Brush->Polys->Element.ModifyItem( Surf.iBrushPoly );

	unguard;
}
void UModel::ModifyAllSurfs( INT UpdateMaster )
{
	guard(UModel::ModifyAllSurfs);

	for( INT i=0; i<Surfs.Num(); i++ )
		ModifySurf( i, UpdateMaster );

	unguard;
}
void UModel::ModifySelectedSurfs( INT UpdateMaster )
{
	guard(UModel::ModifySelectedSurfs);

	for( INT i=0; i<Surfs.Num(); i++ )
		if( Surfs(i).PolyFlags & PF_Selected )
			ModifySurf( i, UpdateMaster );

	unguard;
}
IMPLEMENT_CLASS(UModel);

/*---------------------------------------------------------------------------------------
	UModel implementation.
---------------------------------------------------------------------------------------*/

//
// Lock a model.
//
void UModel::Modify( UBOOL DoTransArrays )
{
	guard(UModel::Modify);

	// Modify all child objects.
	//warning: Don't modify self because model contains a dynamic array.
	if( Polys   ) Polys->Modify();

	unguard;
}

//
// Empty the contents of a model.
//
void UModel::EmptyModel( INT EmptySurfInfo, INT EmptyPolys )
{
	guard(UModel::EmptyModel);

	// Init arrays.
	Nodes		.Empty();
	Bounds		.Empty();
	LeafHulls	.Empty();
	Leaves		.Empty();
	Lights		.Empty();
	LightMap	.Empty();
	LightBits	.Empty();
	Verts		.Empty();
	if( EmptySurfInfo )
	{
		Vectors.Empty();
		Points.Empty();
		for( INT i=0; i<Surfs.Num(); i++ )
			Surfs(i).Decals.Empty();
		Surfs.Empty();
	}
	if( EmptyPolys )
	{
		Polys = new( GetOuter(), NAME_None, RF_Transactional )UPolys;
	}

	// Init variables.
	NumZones		= 0;
	NumSharedSides	= 4;
	NumZones = 0;
	for( INT i=0; i<FBspNode::MAX_ZONES; i++ )
	{
		Zones[i].ZoneActor    = NULL;
		Zones[i].Connectivity = ((QWORD)1)<<i;
		Zones[i].Visibility   = ~(QWORD)0;
	}	

	unguard;
}


//
// Create a new model and allocate all objects needed for it.
//
UModel::UModel( ABrush* Owner, UBOOL InRootOutside )
:	RootOutside	( InRootOutside )
,	Surfs		( this )
,	Vectors		( this )
,	Points		( this )
,	Verts		( this )
,	Nodes		( this )
{
	guard(UModel::UModel);
	SetFlags( RF_Transactional );
	EmptyModel( 1, 1 );
	if( Owner )
	{
		Owner->Brush = this;
		Owner->InitPosRotScale();
	}
	unguard;
}

//
// Build the model's bounds (min and max).
//
void UModel::BuildBound()
{
	guard(UModel::BuildBound);
	if( Polys && Polys->Element.Num() )
	{
		TArray<FVector> Points;
		for( INT i=0; i<Polys->Element.Num(); i++ )
			for( INT j=0; j<Polys->Element(i).NumVertices; j++ )
				Points.AddItem(Polys->Element(i).Vertex[j]);
		BoundingBox    = FBox( &Points(0), Points.Num() );
		BoundingSphere = FSphere( &Points(0), Points.Num() );
	}
	else BoundingBox = FBox(0);
	unguard;
}

//
// Transform this model by its coordinate system.
//
void UModel::Transform( ABrush* Owner )
{
	guard(UModel::Transform);
	check(Owner);

	Polys->Element.ModifyAllItems();

	FModelCoords Coords;
	FLOAT Orientation = Owner->BuildCoords( &Coords, NULL );
	for( INT i=0; i<Polys->Element.Num(); i++ )
		Polys->Element( i ).Transform( Coords, Owner->PrePivot, Owner->Location, Orientation );

	unguard;
}

//
// Returns whether a BSP leaf is potentially visible from another leaf.
//
UBOOL UModel::PotentiallyVisible( INT iLeaf1, INT iLeaf2 )
{
	// This is the amazing superfast patent-pending 1 cpu cycle potential visibility 
	// algorithm programmed by the great Tim Sweeney!
	return 1;
}

/*---------------------------------------------------------------------------------------
	UModel basic implementation.
---------------------------------------------------------------------------------------*/

//
// Shrink all stuff to its minimum size.
//
void UModel::ShrinkModel()
{
	guard(UModel::ShrinkModel);

	Vectors		.Shrink();
	Points		.Shrink();
	Verts		.Shrink();
	Nodes		.Shrink();
	Surfs		.Shrink();
	if( Polys     ) Polys    ->Element.Shrink();
	Bounds		.Shrink();
	LeafHulls	.Shrink();

	unguard;
}

/*---------------------------------------------------------------------------------------
	The End.
---------------------------------------------------------------------------------------*/
