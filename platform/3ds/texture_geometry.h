#ifndef TEEWORLDS_TEXTURE_GEOMETRY_H
#define TEEWORLDS_TEXTURE_GEOMETRY_H
#include <math.h>

// A quad wholly inside one page needs no polygon clipping. Keep the generic
// clipper for page crossings/repeated UVs and ordered arbitrary-quad fallback.
inline int TextureSinglePage(float U0,float V0,float U1,float V1,int W,int H,int PageW,int PageH)
{
	if(U0<0.f || V0<0.f || U1>1.f || V1>1.f) return -1;
	int Cols=(W+PageW-1)/PageW,Rows=(H+PageH-1)/PageH;
	int X0=(int)floorf(U0*W/PageW),Y0=(int)floorf(V0*H/PageH);
	int X1=U0==U1?X0:(int)ceilf(U1*W/PageW)-1;
	int Y1=V0==V1?Y0:(int)ceilf(V1*H/PageH)-1;
	if(X0>=Cols) X0=Cols-1;
	if(X1>=Cols) X1=Cols-1;
	if(Y0>=Rows) Y0=Rows-1;
	if(Y1>=Rows) Y1=Rows-1;
	return X0==X1 && Y0==Y1?Y0*Cols+X0:-1;
}

// Sutherland-Hodgman clipping in texture-coordinate space. Interpolating all
// attributes preserves rotated/freeform quads and gradients across GPU tiles.
struct CClipVertex
{
	float x,y,u,v,r,g,b,a;
};
// Only repartition the two triangles of ONE strictly convex quad. Their screen
// interiors and UV domains must not overlap; crossed/degenerate input keeps the
// historical triangle-major order. Never group separate quads or map layers.
inline bool TextureQuadCanGroupPages(const float *x,const float *y,const float *u,const float *v,const int *Corner)
{
	double Sign[2]={};
	for(int i=0;i<4;i++)
	{
		int j=(i+1)%4,k=(i+2)%4;
		if(!(fabs((double)x[i])<=1048576 && fabs((double)y[i])<=1048576 &&
			fabs((double)u[Corner[i]])<=8 && fabs((double)v[Corner[i]])<=8)) return false;
		double Cross[2]={
			((double)x[j]-x[i])*((double)y[k]-y[j])-((double)y[j]-y[i])*((double)x[k]-x[j]),
			((double)u[Corner[j]]-u[Corner[i]])*((double)v[Corner[k]]-v[Corner[j]])-
				((double)v[Corner[j]]-v[Corner[i]])*((double)u[Corner[k]]-u[Corner[j]])};
		for(int Axis=0;Axis<2;Axis++)
		{
			if(Cross[Axis]==0) return false;
			if(i==0) Sign[Axis]=Cross[Axis];
			else if((Cross[Axis]>0)!=(Sign[Axis]>0)) return false;
		}
	}
	return true;
}
// Conservative candidate bounds only: never modify emitted geometry or UVs.
// Extend the viewport by eight physical pixels and the UV range by four
// texels. Reject extreme/ill-conditioned inputs to the original ordered path.
inline bool TextureVisibleUVBounds(const CClipVertex *p,const float *s,int W,int H,float *Out)
{
	double sx=(double)s[2]-s[0],sy=(double)s[3]-s[1];
	if(!(sx>0 && sx<=1048576 && sy>0 && sy<=1048576) || W<=0 || H<=0) return false;
	for(int i=0;i<3;i++)
		if(!(fabs((double)p[i].x)<=sx*32 && fabs((double)p[i].y)<=sy*32 && fabs((double)p[i].u)<=8 && fabs((double)p[i].v)<=8)) return false;
	for(int i=0;i<4;i++) if(!(fabs((double)s[i])<=(i%2?sy:sx)*32)) return false;
	double x1=(double)p[1].x-p[0].x,y1=(double)p[1].y-p[0].y,x2=(double)p[2].x-p[0].x,y2=(double)p[2].y-p[0].y;
	double det=x1*y2-x2*y1,edge=fabs(x1)+fabs(y1)+fabs(x2)+fabs(y2);
	if(!(fabs(det)>edge*edge*.0001)) return false;
	double xs[]={s[0]-sx*8/400,s[2]+sx*8/400},ys[]={s[1]-sy*8/240,s[3]+sy*8/240};
	for(int axis=0;axis<2;axis++)
	{
		double a0=axis?p[0].v:p[0].u,a1=(axis?p[1].v:p[1].u)-a0,a2=(axis?p[2].v:p[2].u)-a0;
		double A=(a1*y2-a2*y1)/det,B=(x1*a2-x2*a1)/det,lo=1e100,hi=-1e100;
		for(int x=0;x<2;x++) for(int y=0;y<2;y++)
		{
			double v=a0+A*(xs[x]-p[0].x)+B*(ys[y]-p[0].y);if(v<lo) lo=v;if(v>hi) hi=v;
		}
		double margin=4.0/(axis?H:W)+(hi-lo)*.00001;
		if(!(lo>=-1e8 && hi<=1e8)) return false;
		Out[axis]=nextafterf((float)(lo-margin),-HUGE_VALF);Out[axis+2]=nextafterf((float)(hi+margin),HUGE_VALF);
	}
	return true;
}
inline CClipVertex Interpolate(const CClipVertex &A,const CClipVertex &B,float T)
{
	CClipVertex V;
	V.x=A.x+(B.x-A.x)*T; V.y=A.y+(B.y-A.y)*T;
	V.u=A.u+(B.u-A.u)*T; V.v=A.v+(B.v-A.v)*T;
	V.r=A.r+(B.r-A.r)*T; V.g=A.g+(B.g-A.g)*T;
	V.b=A.b+(B.b-A.b)*T; V.a=A.a+(B.a-A.a)*T;
	return V;
}
inline int ClipTextureTriangle(const CClipVertex *pTriangle,float U0,float V0,float U1,float V1,CClipVertex *pResult)
{
	CClipVertex aBuffers[2][12];
	for(int i=0;i<3;i++) aBuffers[0][i]=pTriangle[i];
	int Count=3,Side=0;
	const float aBounds[]={U0,U1,V0,V1};
	for(int Edge=0;Edge<4 && Count;Edge++)
	{
		int NewCount=0;
		CClipVertex *pIn=aBuffers[Side],*pOut=aBuffers[Side^1];
		for(int i=0;i<Count;i++)
		{
			const CClipVertex &A=pIn[i],&B=pIn[(i+1)%Count];
			float Av=Edge<2?A.u:A.v,Bv=Edge<2?B.u:B.v;
			bool Ain=(Edge&1)?Av<=aBounds[Edge]:Av>=aBounds[Edge];
			bool Bin=(Edge&1)?Bv<=aBounds[Edge]:Bv>=aBounds[Edge];
			if(Ain) pOut[NewCount++]=A;
			if(Ain!=Bin) pOut[NewCount++]=Interpolate(A,B,(aBounds[Edge]-Av)/(Bv-Av));
		}
		Count=NewCount;Side^=1;
	}
	for(int i=0;i<Count;i++) pResult[i]=aBuffers[Side][i];
	return Count;
}
#endif
