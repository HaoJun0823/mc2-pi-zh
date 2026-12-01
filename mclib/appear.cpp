//---------------------------------------------------------------------------
//
// Appear.cpp -- File contains the Basic Game Appearance operator overrides
//
//---------------------------------------------------------------------------//
// Copyright (C) Microsoft Corporation. All rights reserved.                 //
//===========================================================================//

//---------------------------------------------------------------------------
// Include Files
#ifndef APPEAR_H
#include"appear.h"
#endif

#ifndef CAMERA_H
#include"camera.h"
#endif

#ifndef APPRTYPE_H
#include"apprtype.h"
#endif

#ifndef DBASEGUI_H
#include"dbasegui.h"
#endif

#ifndef CELINE_H
#include"celine.h"
#endif

#ifndef CEVFX_H
#include"cevfx.h"
#endif

//#ifndef FONT_H
//#include"font.h"
//#endif

extern bool useFog;

//---------------------------------------------------------------------------
// class Appearance
float Appearance::eyeShift (void)
{
	return eye ? eye->overlayShiftX(screenPos.w) : 0.0f;
}

bool Appearance::toEye (float& x, float& y)
{
	if (eye && eye->hidesOverlays())
		return eye->overlayToEye(screenPos, x, y);
	x += eyeShift();
	return true;
}

Stuff::Vector4D Appearance::getEyeScreenPos (void)
{
	Stuff::Vector4D result = screenPos;
	if (!toEye(result.x, result.y))
		result.x = result.y = -10000.0f;		//off screen: nothing for this eye
	return result;
}

void * Appearance::operator new (size_t mySize)
{
	void* result = NULL;
	if (AppearanceTypeList::appearanceHeap && AppearanceTypeList::appearanceHeap->heapReady())
	{
		result = AppearanceTypeList::appearanceHeap->Malloc(mySize);
	}
		
	return(result);
}

//---------------------------------------------------------------------------
void Appearance::operator delete (void * us)
{
	long result;
	if (AppearanceTypeList::appearanceHeap && AppearanceTypeList::appearanceHeap->heapReady())
	{
		result = AppearanceTypeList::appearanceHeap->Free(us);
	}
}		

//---------------------------------------------------------------------------
void Appearance::drawTextHelp (char *text, unsigned long color)
{
	DWORD width, height;
	Stuff::Vector4D moveHere;
	moveHere = screenPos;
	float textY = lowerRight.y;
	float scaleX, scaleY;
	gos_GetEyeMarkerScale(&scaleX, &scaleY);
	if (!toEye(moveHere.x, textY))
		return;

	gos_TextSetAttributes (gosFontHandle, 0, gosFontScale, false, true, false, false);
	gos_TextStringLength(&width,&height,text);

	moveHere.y = textY + 10.0f * scaleY;
	moveHere.x -= width / 2;
	moveHere.z = width;
	moveHere.w = height;

	globalFloatHelp->setFloatHelp(text,moveHere,color,SD_BLACK,1.0f,true,false,false,false);
}

void Appearance::drawTextHelp( char* text )
{
	drawTextHelp( text, SD_GREEN );
}

static const Appearance* calledShotOwner = NULL;
static char calledShotText[64] = "";

void Appearance::setCalledShot (const Appearance* who, const char* text)
{
	calledShotOwner = (text && text[0]) ? who : NULL;
	snprintf(calledShotText, sizeof(calledShotText), "%s", calledShotOwner ? text : "");
}

//---------------------------------------------------------------------------
// The called shot over the bars (drawBars' geometry), in yellow
void Appearance::drawCalledShot (void)
{
	if ((this != calledShotOwner) || !eye)
		return;
	float x = (upperLeft.x + lowerRight.x) / 2.f;
	float y = upperLeft.y;
	if (!toEye(x, y))
		return;

	float scaleX, scaleY;
	gos_GetEyeMarkerScale(&scaleX, &scaleY);
	DWORD width, height;
	gos_TextSetAttributes (gosFontHandle, 0, gosFontScale, false, true, false, false);
	gos_TextStringLength(&width, &height, calledShotText);

	Stuff::Vector4D at;
	at.x = x - width / 2;
	at.y = y - (8.0f + HEIGHT) * eye->getScaleFactor() * scaleY - 4.0f * scaleY - height;
	at.z = width;
	at.w = height;
	globalFloatHelp->setFloatHelp(calledShotText, at, SD_YELLOW, SD_BLACK, 1.0f, true, false, false, false);
}
void Appearance::drawPilotName(char *text, unsigned long color )
{
	DWORD width, height;
	Stuff::Vector4D moveHere;
	moveHere = screenPos;
	float textY = lowerRight.y;
	float scaleX, scaleY;
	gos_GetEyeMarkerScale(&scaleX, &scaleY);
	if (!toEye(moveHere.x, textY))
		return;

	gos_TextSetAttributes (gosFontHandle, 0, gosFontScale, false, true, false, false);
	gos_TextStringLength(&width,&height,text);

	moveHere.y = textY + 10.0f * scaleY + height;
	moveHere.x -= width / 2;
	moveHere.z = width;
	moveHere.w = height;

	globalFloatHelp->setFloatHelp(text,moveHere,color,SD_BLACK,1.0f,true,false,false,false);
}

//---------------------------------------------------------------------------
void Appearance::drawSelectBox (DWORD color)
{
	Stuff::Vector4D				ul, br, pos1, pos2;

	AppearanceType *appearType = getAppearanceType();
	if (appearType && appearType->typeBoundExists())
	{		   
		eye->projectZ(appearType->typeUpperLeft,ul);
		eye->projectZ(appearType->typeLowerRight,br);
		//VR: projected through the eye already; behind it (depth outside
		//[0, 1)) projectZ mirrors them, so no box (as toEye does)
		if (eye->hidesOverlays() &&
			((ul.z < 0.0f) || (ul.z >= 1.0f) || (br.z < 0.0f) || (br.z >= 1.0f)))
			return;
		ul.z = HUD_DEPTH;
		br.z = HUD_DEPTH;
	}
	else
	{
		ul.x = upperLeft.x;
		ul.y = upperLeft.y;
		ul.z = HUD_DEPTH;

		br.x = lowerRight.x;
		br.y = lowerRight.y;
		br.z = HUD_DEPTH;
		if (!toEye(ul.x, ul.y) || !toEye(br.x, br.y))
			return;
	}

	//-----------------------------------------------------
	// Must scale the magic numbers for select bracket
	float scaleX, scaleY;
	gos_GetEyeMarkerScale(&scaleX, &scaleY);
	float offsetsX = 5.0f * eye->getScaleFactor() * scaleX;
	float offsetsY = 5.0f * eye->getScaleFactor() * scaleY;

	pos1.x = float(ul.x-offsetsX);
	pos1.y = float(ul.y-offsetsY);
	pos1.z = ul.z;

	pos2.x = float(ul.x-offsetsX);
	pos2.y = float(ul.y);
	pos2.z = ul.z;
	pos2.w = pos1.w = 1.0f;
	
	{
		LineElement newElement(pos1,pos2,color,NULL,-1);
		newElement.draw();
	}
	
	pos1.x = float(ul.x-offsetsX);
	pos1.y = float(ul.y-offsetsY);
	pos1.z = ul.z;

	pos2.x = float(ul.x);
	pos2.y = float(ul.y-offsetsY);
	pos2.z = ul.z;
	pos2.w = pos1.w = 1.0f;
	
	{
		LineElement newElement(pos1,pos2,color,NULL,-1);
		newElement.draw();
	}
	
	pos1.x = float(br.x+offsetsX);
	pos1.y = float(ul.y-offsetsY);
	pos1.z = ul.z;

	pos2.x = float(br.x+offsetsX);
	pos2.y = float(ul.y);
	pos2.z = ul.z;
	pos2.w = pos1.w = 1.0f;
	
	{
		LineElement newElement(pos1,pos2,color,NULL,-1);
		newElement.draw();
	}
	
	pos1.x = float(br.x+offsetsX);
	pos1.y = float(ul.y-offsetsY);
	pos1.z = ul.z;

	pos2.x = float(br.x);
	pos2.y = float(ul.y-offsetsY);
	pos2.z = ul.z;
	pos2.w = pos1.w = 1.0f;
	
	{
		LineElement newElement(pos1,pos2,color,NULL,-1);
		newElement.draw();
	}
	
	pos1.x = float(br.x+offsetsX);
	pos1.y = float(br.y+offsetsY);
	pos1.z = ul.z;

	pos2.x = float(br.x+offsetsX);
	pos2.y = float(br.y);
	pos2.z = ul.z;
	pos2.w = pos1.w = 1.0f;
	
	{
		LineElement newElement(pos1,pos2,color,NULL,-1);
		newElement.draw();
	}
	
	pos1.x = float(br.x+offsetsX);
	pos1.y = float(br.y+offsetsY);
	pos1.z = ul.z;

	pos2.x = float(br.x);
	pos2.y = float(br.y+offsetsY);
	pos2.z = ul.z;
	pos2.w = pos1.w = 1.0f;
	
	{
		LineElement newElement(pos1,pos2,color,NULL,-1);
		newElement.draw();
	}
	
	pos1.x = float(ul.x-offsetsX);
	pos1.y = float(br.y+offsetsY);
	pos1.z = ul.z;

	pos2.x = float(ul.x-offsetsX);
	pos2.y = float(br.y);
	pos2.z = ul.z;
	pos2.w = pos1.w = 1.0f;
	
	{
		LineElement newElement(pos1,pos2,color,NULL,-1);
		newElement.draw();
	}
	
	pos1.x = float(ul.x-offsetsX);
	pos1.y = float(br.y+offsetsY);
	pos1.z = ul.z;

	pos2.x = float(ul.x);
	pos2.y = float(br.y+offsetsY);
	pos2.z = ul.z;
	pos2.w = pos1.w = 1.0f;
	
	{
		LineElement newElement(pos1,pos2,color,NULL,-1);
		newElement.draw();
	}
}
	
//---------------------------------------------------------------------------
void Appearance::drawSelectBrackets (DWORD color)
{
	float					scaleX, scaleY;
	gos_GetEyeMarkerScale(&scaleX, &scaleY);
	float					offsetsX = 5.0 * eye->getScaleFactor() * scaleX;
	float					offsetsY = 5.0 * eye->getScaleFactor() * scaleY;
	Stuff::Vector4D			pos1;
	Stuff::Vector4D			pos2;
	Stuff::Vector4D			ul, br;

	ul.x = upperLeft.x;
	ul.y = upperLeft.y;
	ul.z = HUD_DEPTH;

	br.x = lowerRight.x;
	br.y = lowerRight.y;
	br.z = HUD_DEPTH;
	if (!toEye(ul.x, ul.y) || !toEye(br.x, br.y))
		return;

	pos1.x = ul.x;
	pos1.y = ul.y;
	pos1.z = ul.z;

	pos2.x = ul.x+offsetsX;
	pos2.y = ul.y;
	pos2.z = ul.z;
	pos2.w = pos1.w = 1.0f;
	
	{
		LineElement newElement(pos1,pos2,color,NULL,-1);
		newElement.draw();
	}

	pos1.x = ul.x;
	pos1.y = ul.y;
	pos1.z = ul.z;

	pos2.x = ul.x;
	pos2.y = ul.y+offsetsY;
	pos2.z = ul.z;
	pos2.w = pos1.w = 1.0f;
	
	{
		LineElement newElement(pos1,pos2,color,NULL,-1);
		newElement.draw();
	}
	
	pos1.x = br.x;
	pos1.y = ul.y;
	pos1.z = ul.z;

	pos2.x = br.x;
	pos2.y = ul.y+offsetsY;
	pos2.z = ul.z;
	pos2.w = pos1.w = 1.0f;
	
	{
		LineElement newElement(pos1,pos2,color,NULL,-1);
		newElement.draw();
	}
	
	pos1.x = br.x;
	pos1.y = ul.y;
	pos1.z = ul.z;

	pos2.x = br.x-offsetsX;
	pos2.y = ul.y;
	pos2.z = ul.z;
	pos2.w = pos1.w = 1.0f;
	
	{
		LineElement newElement(pos1,pos2,color,NULL,-1);
		newElement.draw();
	}

	pos1.x = ul.x;
	pos1.y = br.y;
	pos1.z = br.z;

	pos2.x = ul.x;
	pos2.y = br.y-offsetsY;
	pos2.z = br.z;
	pos2.w = pos1.w = 1.0f;
	
	{
		LineElement newElement(pos1,pos2,color,NULL,-1);
		newElement.draw();
	}
	
	pos1.x = ul.x;
	pos1.y = br.y;
	pos1.z = br.z;

	pos2.x = ul.x+offsetsX;
	pos2.y = br.y;
	pos2.z = br.z;
	pos2.w = pos1.w = 1.0f;
	
	{
		LineElement newElement(pos1,pos2,color,NULL,-1);
		newElement.draw();
	}
	
	
 	pos1.x = br.x;
	pos1.y = br.y;
	pos1.z = br.z;

	pos2.x = br.x;
	pos2.y = br.y-offsetsY;
	pos2.z = ul.z;
	pos2.w = pos1.w = 1.0f;
	
	{
		LineElement newElement(pos1,pos2,color,NULL,-1);
		newElement.draw();
	}
	
 	pos1.x = br.x;
	pos1.y = br.y;
	pos1.z = br.z;

	pos2.x = br.x-offsetsX;
	pos2.y = br.y;
	pos2.z = ul.z;
	pos2.w = pos1.w = 1.0f;
	
	{
		LineElement newElement(pos1,pos2,color,NULL,-1);
		newElement.draw();
	}
}
	
//-----------------------------------------------------------------------------
void DrawBox(float l, float t, float r, float b)
{
	Stuff::Vector4D		p1, p2;

	p1.x = l;
	p1.y = t;
	p1.z = HUD_DEPTH;
	p1.w = 1.0;

	p2.x = r;
	p2.y = t;
	p2.z = HUD_DEPTH;
	p2.w = 1.0;

	{
		LineElement newElement(p1,p2,SD_BLACK,NULL,-1);
		newElement.draw();
	}

	p1.x = r;
	p1.y = t;

	p2.x = r;
	p2.y = b;

	{
		LineElement newElement(p1,p2,SD_BLACK,NULL,-1);
		newElement.draw();
	}

	p1.x = r;
	p1.y = b;

	p2.x = l;
	p2.y = b;

	{
		LineElement newElement(p1,p2,SD_BLACK,NULL,-1);
		newElement.draw();
	}

	p1.x = l;
	p1.y = t;

	p2.x = l;
	p2.y = b;

	{
		LineElement newElement(p1,p2,SD_BLACK,NULL,-1);
		newElement.draw();
	}
}

void Appearance::drawIcon( unsigned long bmpHandle, unsigned long bmpWidth,
						  unsigned long bmpHeight, unsigned long color, 
						  unsigned long where )
{
	// above the object's bounds, centred (toEye: for the eye being drawn)
	float			anchorX = (upperLeft.x + lowerRight.x)/2.f;
	float			anchorY = upperLeft.y;
	if (!toEye(anchorX, anchorY))
		return;

	// ignoring where for now
	float			scaleX, scaleY;
	gos_GetEyeMarkerScale(&scaleX, &scaleY);
	float			offset = 8.0 * eye->getScaleFactor() * scaleY;
	float			trueHeight = HEIGHT * eye->getScaleFactor() * scaleY;
	float			iconWidth = bmpWidth * scaleX;
	float			iconHeight = bmpHeight * scaleY;
	float			Y = anchorY - offset - trueHeight -  2 * iconHeight;
	float			X = anchorX - iconWidth/2.f;

	gos_VERTEX v[4]; 

	for ( int i = 0; i < 4; i ++ )
	{
		v[i].argb = color;
		v[i].frgb = 0;
		v[i].z = 0.f;
		v[i].rhw = .5f;
		v[i].x = X;
		v[i].y = Y;
		v[i].u = .25; // might want to pass these in too....
		v[i].v = 0.f;
	}

	v[2].x = v[3].x = X + iconWidth;
	v[1].y = v[2].y = Y + iconHeight;
	v[2].u = v[3].u = 9.f/16.f;
	v[1].v = v[2].v = 5.f/16.f;

	gos_VERTEX v1[3];
	v1[0] = v[0];
	v1[1] = v[2];
	v1[2] = v[3];
	mcTextureManager->addVertices(bmpHandle,v,MC2_ISHUDLMNT);
	mcTextureManager->addVertices(bmpHandle,v1,MC2_ISHUDLMNT); 
}
	
//---------------------------------------------------------------------------
void Appearance::drawBars (void)
{
	// above the object's bounds, centred (toEye: for the eye being drawn)
	float			anchorX = (upperLeft.x + lowerRight.x)/2.f;
	float			anchorY = upperLeft.y;
	if (!toEye(anchorX, anchorY))
		return;

	//-----------------------------------------
	// Change to GOS DrawQuad code for HWare!!
	float			scaleX, scaleY;
	gos_GetEyeMarkerScale(&scaleX, &scaleY);
	float			offset = 8.0 * eye->getScaleFactor() * scaleY;		//Remember, EVEN numbers!!!
	float			trueWidth = WIDTH * eye->getScaleFactor() * 2 * scaleX;
	float			trueHeight = HEIGHT * eye->getScaleFactor() * scaleY;
	float			topY = anchorY - offset - trueHeight;
	float			leftX = anchorX - trueWidth / 2;
	//VR: no whole pixels, the bar moves smoothly under the eye (see toEye)
	if (!eye->hidesOverlays())
		leftX = floor(leftX);
	
	DWORD					color;
	
	if (barStatus > 1.0f)
		barStatus = 1.0f;

	if (!barColor)
	{
		if (barStatus >= 0.5)
			color = SB_GREEN;
		else if (barStatus > 0.2)
			color = SB_YELLOW;
		else if ( barStatus )
			color = SB_RED;
		else
			color = 0;
	}
	else
		color = barColor;
		
	float barLength = trueWidth * barStatus;

	gos_VERTEX vertices[4];
	
	vertices[0].x 		= leftX - scaleX;
	vertices[0].y 		= topY - scaleY;
	vertices[0].z		= HUD_DEPTH;
	vertices[0].rhw		= 0.5;
	vertices[0].u		= 0.0;
	vertices[0].v		= 0.0;
	vertices[0].argb	= color | 0xff000000;	  //Factor out the alpha color!!
	vertices[0].frgb	= 0x00000000; 
	
	vertices[1].x 		= leftX + barLength + scaleX;
	vertices[1].y 		= topY - scaleY;
	vertices[1].z		= HUD_DEPTH;
	vertices[1].rhw		= 0.5;
	vertices[1].u		= 0.0;
	vertices[1].v		= 0.0;
	vertices[1].argb	= color | 0xff000000;     //Factor out the alpha color!! 
	vertices[1].frgb	= 0x00000000; 
	
	vertices[2].x 		= leftX + barLength + scaleX;
	vertices[2].y 		= topY + trueHeight + scaleY;
	vertices[2].z		= HUD_DEPTH;
	vertices[2].rhw		= 0.5;
	vertices[2].u		= 0.0;
	vertices[2].v		= 0.0;
	vertices[2].argb	= color | 0xff000000;     //Factor out the alpha color!! 
	vertices[2].frgb	= 0x00000000; 
	
	vertices[3].x 		= leftX - scaleX;
	vertices[3].y 		= topY + trueHeight + scaleY;
	vertices[3].z		= HUD_DEPTH;
	vertices[3].rhw		= 0.5;
	vertices[3].u		= 0.0;
	vertices[3].v		= 0.0;
	vertices[3].argb	= color | 0xff000000;     //Factor out the alpha color!! 
	vertices[3].frgb	= 0x00000000; 
		
	PolygonQuadElement newElement;
	newElement.init(vertices);

	gos_SetRenderState( gos_State_Fog, 0);

	newElement.draw();
	
	DrawBox(vertices[0].x,vertices[0].y,(leftX + trueWidth + scaleX),vertices[2].y);

	DWORD fogColor = eye->fogColor;

	//-----------------------------------------------------
	// FOG time.  Set Render state to FOG on!
	if (useFog)
	{
		gos_SetRenderState( gos_State_Fog, fogColor);
	}
}

//---------------------------------------------------------------------------
