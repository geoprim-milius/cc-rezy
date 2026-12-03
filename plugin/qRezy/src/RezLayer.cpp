#include "RezLayer.h"
#include "Perf.h"
#include "RezLine.h"

#include <ccPointCloud.h>
#include <ccPolyline.h>

#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#include <ccGenericGLDisplay.h>

#include <QFont>
#include <QFontMetrics>
#include <QImage>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QOpenGLTexture>
#include <QPainter>
#include <QOpenGLFunctions_2_1>

#include <algorithm>
#include <cmath>

bool& RezLayer::cacheEnabled()
{
	static bool on = !qEnvironmentVariableIsSet( "QREZY_NOCACHE" );
	return on;
}

RezLayer::~RezLayer()
{
	const bool same = QOpenGLContext::currentContext() == m_ctx;
	clearTexCache( same );
	if ( same )
	{
		delete m_fbo;
	}
	m_fbo = nullptr;
}

void RezLayer::clearTexCache( bool canDelete )
{
	if ( canDelete )
	{
		for ( auto it = m_texCache.begin(); it != m_texCache.end(); ++it )
		{
			delete it->tex;
		}
	}
	// jinak (jiný kontext OpenGL) textury nejde uvolnit – jen zapomenout
	m_texCache.clear();
	m_texPixels = 0;
}

RezLayer::TexEntry& RezLayer::texFor( const QString& text, const QFont& f, const ccColor::Rgb& col )
{
	const QString key = f.key() + QChar( 0x1f ) + QString::number( ( col.r << 16 ) | ( col.g << 8 ) | col.b ) + QChar( 0x1f ) + text;
	TexEntry& te = m_texCache[key];
	if ( !te.tex )
	{
		QFontMetrics fm( f );
		te.w = fm.horizontalAdvance( text ) + 2;
		te.h = fm.height();
		te.ascent = fm.ascent();
		te.descent = fm.descent();
		const QRect br = fm.boundingRect( text );
		te.bTop = br.y();
		te.bH = br.height();
		te.bW = br.width();
		te.advSp = fm.horizontalAdvance( text + QStringLiteral( "  " ) );
		QImage img( std::max( 1, te.w ), std::max( 1, te.h ), QImage::Format_RGBA8888_Premultiplied );
		img.fill( Qt::transparent );
		{
			QPainter pnt( &img );
			pnt.setFont( f );
			pnt.setPen( QColor( col.r, col.g, col.b ) );
			pnt.drawText( 1, fm.ascent(), text );
		}
		te.tex = new QOpenGLTexture( img.mirrored() );
		te.tex->setMinificationFilter( QOpenGLTexture::Linear );
		te.tex->setMagnificationFilter( QOpenGLTexture::Linear );
		m_texPixels += static_cast<qint64>( img.width() ) * img.height();
	}
	te.lastFrame = m_frame;
	return te;
}

void RezLayer::drawTextCC( QOpenGLFunctions_2_1* gl, double cx, double cy, const QString& text, const QFont& f, const ccColor::Rgb& col, int x, int y, float bkAlpha )
{
	// stejné umístění jako ccGLWindowInterface::displayText( ALIGN_HLEFT | ALIGN_VBOTTOM ) + renderText
	const TexEntry& te = texFor( text, f, col );
	if ( bkAlpha > 0.0f )
	{
		const int margin = std::max( te.h / 4, te.descent + 1 );
		const int textHeight = -te.bTop - te.descent;
		const double xb = x - cx;
		const double yb = ( y + te.bTop + te.descent ) - cy;
		gl->glPushAttrib( GL_COLOR_BUFFER_BIT );
		gl->glEnable( GL_BLEND );
		gl->glBlendFuncSeparate( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA );
		gl->glColor4f( ( 255 - col.r ) / 255.f, ( 255 - col.g ) / 255.f, ( 255 - col.b ) / 255.f, bkAlpha );
		gl->glBegin( GL_QUADS );
		gl->glVertex2d( xb - margin, yb - margin );
		gl->glVertex2d( xb + te.bW + margin, yb - margin );
		gl->glVertex2d( xb + te.bW + margin, yb + textHeight + margin );
		gl->glVertex2d( xb - margin, yb + textHeight + margin );
		gl->glEnd();
		gl->glPopAttrib();
	}
	const double ox = ( x - 1 ) - cx;
	const double oy = ( y + te.bTop + te.bH + 1 - te.ascent ) - cy; // účaří
	const double y0 = -te.descent;
	const double y1 = te.h - te.descent;
	gl->glPushAttrib( GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_TEXTURE_BIT );
	gl->glEnable( GL_TEXTURE_2D );
	gl->glEnable( GL_BLEND );
	gl->glBlendFunc( GL_ONE, GL_ONE_MINUS_SRC_ALPHA );
	te.tex->bind();
	gl->glColor4f( 1.f, 1.f, 1.f, 1.f );
	gl->glBegin( GL_QUADS );
	gl->glTexCoord2d( 0, 0 );
	gl->glVertex2d( ox, oy + y0 );
	gl->glTexCoord2d( 1, 0 );
	gl->glVertex2d( ox + te.w, oy + y0 );
	gl->glTexCoord2d( 1, 1 );
	gl->glVertex2d( ox + te.w, oy + y1 );
	gl->glTexCoord2d( 0, 1 );
	gl->glVertex2d( ox, oy + y1 );
	gl->glEnd();
	te.tex->release();
	gl->glPopAttrib();
}

std::vector<ccPolyline*> RezLayer::collectLines() const
{
	std::vector<ccPolyline*> out;
	ccHObject* g = linesGroup ? linesGroup() : nullptr;
	if ( !g || !linesDisplay )
	{
		return out;
	}
	for ( unsigned i = 0; i < g->getChildrenNumber(); ++i )
	{
		ccHObject* ch = g->getChild( i );
		if ( !ch || !ch->isA( CC_TYPES::POLY_LINE ) || ch->getDisplay() != linesDisplay )
		{
			continue;
		}
		auto* p = static_cast<ccPolyline*>( ch );
		// stejné podmínky jako ccHObject::draw + ccPolyline::drawMeOnly ve 3D průchodu
		if ( !p->isEnabled() || !p->isVisible() || p->is2DMode() || p->size() < 2 )
		{
			continue;
		}
		out.push_back( p );
	}
	return out;
}

void RezLayer::drawLines( QOpenGLFunctions_2_1* gl, const ccGLCameraParameters& cam, const CC_DRAW_CONTEXT& context, const std::vector<ccPolyline*>& lines )
{
	if ( lines.empty() )
	{
		return;
	}
	// ve 2D průchodu nastavit 3D promítání okna a čáry nakreslit jako CloudCompare ve 3D průchodu
	gl->glPushAttrib( GL_ENABLE_BIT | GL_LINE_BIT | GL_CURRENT_BIT );
	gl->glDisable( GL_DEPTH_TEST );
	gl->glDisable( GL_TEXTURE_2D );
	gl->glDisable( GL_BLEND );
	// hloubku (z) zploštit: čáry nejsou mezi objekty okna, CloudCompare podle nich nepočítá
	// přední / zadní ořezovou rovinu – jinak by se čáry nad mračnem mohly oříznout
	ccGLMatrixd proj = cam.projectionMat;
	proj.data()[2] = 0.0;
	proj.data()[6] = 0.0;
	proj.data()[10] = 0.0;
	proj.data()[14] = 0.0;
	gl->glMatrixMode( GL_PROJECTION );
	gl->glPushMatrix();
	gl->glLoadMatrixd( proj.data() );
	gl->glMatrixMode( GL_MODELVIEW );
	gl->glPushMatrix();
	gl->glLoadMatrixd( cam.modelViewMat.data() );
	for ( ccPolyline* p : lines )
	{
		ccColor::Rgb c;
		if ( p->isColorOverridden() )
		{
			const ccColor::Rgba& t = p->getTempColor();
			c = ccColor::Rgb( t.r, t.g, t.b );
		}
		else if ( p->colorsShown() )
		{
			c = p->getColor();
		}
		else
		{
			c = ccColor::Rgb( context.pointsDefaultCol.r, context.pointsDefaultCol.g, context.pointsDefaultCol.b );
		}
		gl->glColor3ub( c.r, c.g, c.b );
		const PointCoordinateType w = p->getWidth();
		gl->glLineWidth( w != 0 ? static_cast<GLfloat>( w ) : 1.0f );
		const auto* rl = dynamic_cast<const RezLine*>( p );
		const bool dash = rl && rl->dashed();
		if ( dash )
		{
			gl->glEnable( GL_LINE_STIPPLE );
			gl->glLineStipple( RezLine::dashFactor(), 0x00FF );
		}
		gl->glBegin( GL_LINE_STRIP );
		const unsigned n = p->size();
		for ( unsigned i = 0; i < n; ++i )
		{
			const CCVector3* P = p->getPoint( i );
			gl->glVertex3f( P->x, P->y, P->z );
		}
		if ( p->isClosed() )
		{
			const CCVector3* P = p->getPoint( 0 );
			gl->glVertex3f( P->x, P->y, P->z );
		}
		gl->glEnd();
		if ( dash )
		{
			gl->glDisable( GL_LINE_STIPPLE );
		}
	}
	gl->glMatrixMode( GL_PROJECTION );
	gl->glPopMatrix();
	gl->glMatrixMode( GL_MODELVIEW );
	gl->glPopMatrix();
	gl->glPopAttrib();
}

quint64 RezLayer::signature( const ccGLCameraParameters& cam, const QFont& base, const std::vector<ccPolyline*>& lines ) const
{
	// otisk pohledu a položek: změní se při posunu / přiblížení / změně kresby, ne při pohybu kříže
	quint64 h = 1469598103934665603ULL;
	auto mix = [&h]( const void* p, size_t n )
	{
		const unsigned char* b = static_cast<const unsigned char*>( p );
		for ( size_t i = 0; i < n; ++i )
		{
			h ^= b[i];
			h *= 1099511628211ULL;
		}
	};
	auto mixU = [&h]( quint64 v ) { h ^= v + 0x9e3779b97f4a7c15ULL + ( h << 6 ) + ( h >> 2 ); };
	mix( cam.modelViewMat.data(), 16 * sizeof( double ) );
	mix( cam.projectionMat.data(), 16 * sizeof( double ) );
	mix( cam.viewport, 4 * sizeof( int ) );
	mixU( qHash( base.key() ) );
	mixU( items.size() );
	for ( const Item& it : items )
	{
		mix( it.P.u, 3 * sizeof( double ) );
		mix( it.dir.u, 3 * sizeof( double ) );
		mix( it.up.u, 3 * sizeof( double ) );
		mix( &it.height, sizeof( double ) );
		mixU( qHash( it.text ) );
		mixU( qHash( it.text2 ) );
		mixU( qHash( it.text3 ) );
		mixU( ( quint64( it.color.r ) << 16 ) | ( quint64( it.color.g ) << 8 ) | it.color.b );
		mixU( ( quint64( it.color2.r ) << 16 ) | ( quint64( it.color2.g ) << 8 ) | it.color2.b );
		mixU( ( quint64( it.color3.r ) << 16 ) | ( quint64( it.color3.g ) << 8 ) | it.color3.b );
		mixU( ( quint64( it.markerColor.r ) << 16 ) | ( quint64( it.markerColor.g ) << 8 ) | it.markerColor.b );
		mixU( ( it.marker ? 1u : 0u ) | ( it.background ? 2u : 0u ) | ( it.pin ? 4u : 0u ) );
		mix( &it.lineWidth, sizeof( float ) );
		mixU( it.segs.size() );
		for ( const CCVector3d& s : it.segs )
		{
			mix( s.u, 3 * sizeof( double ) );
		}
	}
	mixU( lines.size() );
	mixU( static_cast<quint64>( RezLine::dashFactor() ) );
	for ( ccPolyline* p : lines )
	{
		const void* pp = p;
		mix( &pp, sizeof( pp ) );
		const ccColor::Rgb col = p->getColor();
		const ccColor::Rgba tc = p->getTempColor();
		mixU( ( quint64( col.r ) << 16 ) | ( quint64( col.g ) << 8 ) | col.b );
		mixU( ( quint64( tc.r ) << 24 ) | ( quint64( tc.g ) << 16 ) | ( quint64( tc.b ) << 8 ) | ( p->isColorOverridden() ? 1u : 0u ) );
		const auto* rl = dynamic_cast<const RezLine*>( p );
		mixU( ( p->colorsShown() ? 1u : 0u ) | ( p->isClosed() ? 2u : 0u ) | ( rl && rl->dashed() ? 4u : 0u ) );
		const PointCoordinateType w = p->getWidth();
		mix( &w, sizeof( w ) );
		const unsigned n = p->size();
		mixU( n );
		// souřadnice vrcholů (posun konce, úprava čáry) – rychlý otisk celého pole vrcholů
		if ( auto* pc = dynamic_cast<ccPointCloud*>( p->getAssociatedCloud() ) )
		{
			if ( pc->size() > 0 )
			{
				mixU( qHashBits( pc->getPoint( 0 ), static_cast<size_t>( pc->size() ) * sizeof( CCVector3 ) ) );
				mixU( pc->size() );
			}
		}
		else
		{
			for ( unsigned i = 0; i < n; ++i )
			{
				mix( p->getPoint( i )->u, sizeof( CCVector3 ) );
			}
		}
	}
	return h == 0 ? 1 : h;
}

void RezLayer::drawMeOnly( CC_DRAW_CONTEXT& context )
{
	if ( PerfStats::on() && MACRO_Draw3D( context ) )
	{
		PerfStats::add( "3D průchod (mračno, čáry)", 0.0 ); // měření F12: kolikrát se kreslilo i mračno a čáry
	}
	if ( !MACRO_Draw2D( context ) || !MACRO_Foreground( context ) || !context.display )
	{
		return;
	}
	const std::vector<ccPolyline*> lines = collectLines();
	if ( items.empty() && temp.empty() && lines.empty() )
	{
		return;
	}
	PerfScope perf_( "popisky (texty, kóty)" );
	QOpenGLContext* ctx = QOpenGLContext::currentContext();
	if ( ctx != m_ctx )
	{
		clearTexCache( false );
		m_fbo = nullptr; // patřil jinému kontextu – nejde uvolnit
		m_fboSig = 0;
		m_ctx = ctx;
	}
	++m_frame;
	QOpenGLFunctions_2_1* gl = context.glFunctions<QOpenGLFunctions_2_1>();
	if ( !gl || !ctx )
	{
		return;
	}
	ccGLCameraParameters cam;
	context.display->getGLCameraParameters( cam );
	const double cx = cam.viewport[2] / 2.0;
	const double cy = cam.viewport[3] / 2.0;

	QFont base = context.display->getTextDisplayFont();
	if ( base.key() != m_baseFontKey )
	{
		m_baseFontKey = base.key();
		m_fontCache.clear();
	}

	bool itemsDone = false;
	const int W = cam.viewport[2];
	const int H = cam.viewport[3];
	if ( ( !items.empty() || !lines.empty() ) && cacheEnabled() && !m_fboFailed && W > 0 && H > 0 )
	{
		// celá vrstva (items) do obrázku okna; znovu jen při změně pohledu nebo kresby
		QOpenGLFunctions* f = ctx->functions();
		GLint prevFbo = 0;
		GLint vp[4] = { 0, 0, W, H };
		f->glGetIntegerv( GL_FRAMEBUFFER_BINDING, &prevFbo );
		f->glGetIntegerv( GL_VIEWPORT, vp );
		if ( !m_fbo || m_fbo->width() != W || m_fbo->height() != H )
		{
			delete m_fbo;
			m_fbo = new QOpenGLFramebufferObject( W, H, QOpenGLFramebufferObject::NoAttachment, GL_TEXTURE_2D, GL_RGBA8 );
			// konstruktor může přepnout cíl kreslení – vrátit ten, do kterého kreslí CloudCompare
			f->glBindFramebuffer( GL_FRAMEBUFFER, static_cast<GLuint>( prevFbo ) );
			m_fboSig = 0;
			if ( !m_fbo->isValid() )
			{
				delete m_fbo;
				m_fbo = nullptr;
				m_fboFailed = true; // grafika to neumí – kreslit přímo
			}
		}
		if ( m_fbo )
		{
			const quint64 sig = signature( cam, base, lines );
			if ( sig != m_fboSig )
			{
				PerfScope perfB_( "popisky – nové vykreslení" );
				f->glBindFramebuffer( GL_FRAMEBUFFER, m_fbo->handle() );
				f->glViewport( 0, 0, W, H );
				gl->glPushAttrib( GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT );
				gl->glDisable( GL_DEPTH_TEST );
				gl->glClearColor( 0.f, 0.f, 0.f, 0.f );
				gl->glClear( GL_COLOR_BUFFER_BIT );
				drawLines( gl, cam, context, lines );
				for ( const Item& it : items )
				{
					drawItem( gl, cam, base, it );
				}
				gl->glPopAttrib();
				f->glBindFramebuffer( GL_FRAMEBUFFER, static_cast<GLuint>( prevFbo ) );
				f->glViewport( vp[0], vp[1], vp[2], vp[3] );
				m_fboSig = sig;
			}
			// hotový obrázek vrstvy přes celé okno (předem vynásobená průhlednost)
			gl->glPushAttrib( GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_TEXTURE_BIT );
			gl->glEnable( GL_TEXTURE_2D );
			gl->glEnable( GL_BLEND );
			gl->glBlendFunc( GL_ONE, GL_ONE_MINUS_SRC_ALPHA );
			gl->glBindTexture( GL_TEXTURE_2D, m_fbo->texture() );
			gl->glColor4f( 1.f, 1.f, 1.f, 1.f );
			gl->glBegin( GL_QUADS );
			gl->glTexCoord2d( 0, 0 );
			gl->glVertex2d( -cx, -cy );
			gl->glTexCoord2d( 1, 0 );
			gl->glVertex2d( W - cx, -cy );
			gl->glTexCoord2d( 1, 1 );
			gl->glVertex2d( W - cx, H - cy );
			gl->glTexCoord2d( 0, 1 );
			gl->glVertex2d( -cx, H - cy );
			gl->glEnd();
			gl->glBindTexture( GL_TEXTURE_2D, 0 );
			gl->glPopAttrib();
			itemsDone = true;
		}
	}
	if ( !itemsDone )
	{
		drawLines( gl, cam, context, lines );
		for ( const Item& it : items )
		{
			drawItem( gl, cam, base, it );
		}
	}
	for ( const Item& it : temp )
	{
		drawItem( gl, cam, base, it );
	}

	// staré textury (texty, které už nejsou vidět) uvolnit, ať cache neroste donekonečna
	if ( m_texCache.size() > 3000 || m_texPixels > 40000000 ) // ~160 MB v grafické kartě
	{
		for ( auto it = m_texCache.begin(); it != m_texCache.end(); )
		{
			if ( it->lastFrame != m_frame )
			{
				m_texPixels -= static_cast<qint64>( std::max( 1, it->w ) ) * std::max( 1, it->h );
				delete it->tex;
				it = m_texCache.erase( it );
			}
			else
			{
				++it;
			}
		}
	}
}

void RezLayer::drawItem( QOpenGLFunctions_2_1* gl, const ccGLCameraParameters& cam, const QFont& base, const Item& it )
{
	const double cx = cam.viewport[2] / 2.0;
	const double cy = cam.viewport[3] / 2.0;
	if ( !it.segs.empty() )
	{
		gl->glColor3ub( it.color.r, it.color.g, it.color.b );
		gl->glLineWidth( it.lineWidth );
		gl->glBegin( GL_LINES );
		for ( size_t k = 0; k + 1 < it.segs.size(); k += 2 )
		{
			CCVector3d A;
			CCVector3d B;
			if ( cam.project( it.segs[k], A ) && cam.project( it.segs[k + 1], B ) )
			{
				gl->glVertex2d( A.x - cx, A.y - cy );
				gl->glVertex2d( B.x - cx, B.y - cy );
			}
		}
		gl->glEnd();
		gl->glLineWidth( 1.0f );
		if ( it.text.isEmpty() )
		{
			return;
		}
	}
	CCVector3d S;
	if ( !cam.project( it.P, S ) )
	{
		return;
	}
	if ( S.x < -50 || S.y < -50 || S.x > cam.viewport[2] + 50 || S.y > cam.viewport[3] + 50 )
	{
		return;
	}
	if ( it.pin )
	{
		// špendlík: jehla šikmo nahoru, kulatá hlavička
		const double x = S.x - cx;
		const double y = S.y - cy;
		const double hx = x + 14.0;
		const double hy = y + 26.0;
		gl->glLineWidth( 3.0f );
		gl->glColor3ub( 40, 40, 40 );
		gl->glBegin( GL_LINES );
		gl->glVertex2d( x, y );
		gl->glVertex2d( hx, hy );
		gl->glEnd();
		gl->glLineWidth( 1.0f );
		gl->glColor3ub( 235, 40, 40 );
		gl->glBegin( GL_TRIANGLE_FAN );
		gl->glVertex2d( hx, hy );
		for ( int k = 0; k <= 24; ++k )
		{
			const double a = k * 2.0 * M_PI / 24.0;
			gl->glVertex2d( hx + 8.0 * std::cos( a ), hy + 8.0 * std::sin( a ) );
		}
		gl->glEnd();
		gl->glColor3ub( 255, 255, 255 );
		gl->glPointSize( 4.0f );
		gl->glBegin( GL_POINTS );
		gl->glVertex2d( hx - 2.5, hy + 2.5 );
		gl->glEnd();
		gl->glPointSize( 1.0f );
		return;
	}
	if ( it.marker )
	{
		// křížek ve 2D (souřadnice od středu okna)
		const double x = S.x - cx;
		const double y = S.y - cy;
		const double r = 4.0;
		gl->glColor3ub( it.markerColor.r, it.markerColor.g, it.markerColor.b );
		gl->glLineWidth( 1.5f );
		gl->glBegin( GL_LINES );
		gl->glVertex2d( x - r, y - r );
		gl->glVertex2d( x + r, y + r );
		gl->glVertex2d( x - r, y + r );
		gl->glVertex2d( x + r, y - r );
		gl->glEnd();
		gl->glLineWidth( 1.0f );
	}
	if ( it.text.isEmpty() )
	{
		return;
	}
	QFont f = base;
	if ( it.height > 0.0 )
	{
		// výška písma podle měřítka
		CCVector3d S2;
		if ( !cam.project( it.P + it.up * it.height, S2 ) )
		{
			return;
		}
		// skutečná velikost, ale aspoň čitelná
		const double px = std::sqrt( ( S2.x - S.x ) * ( S2.x - S.x ) + ( S2.y - S.y ) * ( S2.y - S.y ) );
		const int pxKey = static_cast<int>( std::lround( std::min( 4000.0, px ) * 8.0 ) );
		auto fc = m_fontCache.constFind( pxKey );
		if ( fc == m_fontCache.constEnd() )
		{
			int fpx = static_cast<int>( std::max( 11.0, std::min( 300.0, px * 1.35 ) ) );
			f.setPixelSize( fpx );
			{
				// výška velkých písmen a číslic = výška textu (jako v MicroStationu), aspoň čitelná
				const double cap = QFontMetricsF( f ).capHeight();
				if ( cap > 0.0 )
				{
					fpx = static_cast<int>( std::lround( std::max( 11.0, std::min( 300.0, fpx * px / cap ) ) ) );
					f.setPixelSize( fpx );
				}
			}
			int stretch = 100;
			{
				// šířka písma jako v DGN (romans, šířka = 0,5 × výška → číslice ≈ 0,476 × výška)
				const QFontMetricsF fm0( f );
				const double adv = fm0.horizontalAdvance( QLatin1Char( '0' ) );
				if ( adv > 0.0 )
				{
					stretch = std::max( 25, std::min( 400, static_cast<int>( std::lround( 100.0 * 0.476 * ( fpx / 1.35 ) / adv ) ) ) );
				}
			}
			fc = m_fontCache.insert( pxKey, qMakePair( fpx, stretch ) );
		}
		f.setPixelSize( fc->first );
		f.setStretch( fc->second );
		CCVector3d S3;
		if ( it.dir.norm2() > 1e-12 && cam.project( it.P + it.dir * it.height, S3 ) && ( std::abs( S3.x - S.x ) + std::abs( S3.y - S.y ) ) > 1e-6 )
		{
			// natočený text: vykreslit do obrázku a ten natočit (displayText natáčet neumí)
			const double th = std::atan2( S3.y - S.y, S3.x - S.x );
			TexEntry& te = texFor( it.text, f, it.color );
			te.lastFrame = m_frame;
			QOpenGLTexture& tex = *te.tex;
			const int w = te.w;
			const int h = te.h;
			const double c = std::cos( th );
			const double s = std::sin( th );
			const double ox = S.x - cx;
			const double oy = S.y - cy;
			const double y0 = -te.descent;
			const double y1 = h - te.descent;
			auto V = [&]( double u, double v ) { gl->glVertex2d( ox + u * c - v * s, oy + u * s + v * c ); };
			gl->glPushAttrib( GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_TEXTURE_BIT );
			gl->glEnable( GL_TEXTURE_2D );
			gl->glEnable( GL_BLEND );
			gl->glBlendFunc( GL_ONE, GL_ONE_MINUS_SRC_ALPHA );
			tex.bind();
			gl->glColor4f( 1.f, 1.f, 1.f, 1.f );
			gl->glBegin( GL_QUADS );
			gl->glTexCoord2d( 0, 0 );
			V( 0, y0 );
			gl->glTexCoord2d( 1, 0 );
			V( w, y0 );
			gl->glTexCoord2d( 1, 1 );
			V( w, y1 );
			gl->glTexCoord2d( 0, 1 );
			V( 0, y1 );
			gl->glEnd();
			tex.release();
			gl->glPopAttrib();
			return;
		}
		// displayText kreslí písmo pod zadaný bod → posun nahoru, aby P byl levý dolní roh textu (jako v DGN)
		drawTextCC( gl, cx, cy, it.text, f, it.color, static_cast<int>( S.x ), static_cast<int>( S.y + texFor( it.text, f, it.color ).ascent ), 0.0f );
	}
	else
	{
		// číslo bodu a za ním kód (každý svou barvou), případně s tmavým podkladem
		f.setPointSize( std::max( 7, f.pointSize() ) );
		f.setBold( true );
		const float bk = it.background ? 0.55f : 0.0f;
		const int x = static_cast<int>( S.x ) + 7;
		const int y = static_cast<int>( S.y ) + 4;
		drawTextCC( gl, cx, cy, it.text, f, it.color, x, y, bk );
		const TexEntry& t1 = texFor( it.text, f, it.color );
		const int advSp = t1.advSp;
		const int lineH = t1.h;
		if ( !it.text2.isEmpty() )
		{
			QFont f2 = f;
			f2.setBold( false );
			drawTextCC( gl, cx, cy, it.text2, f2, it.color2, x + advSp, y, bk );
		}
		if ( !it.text3.isEmpty() )
		{
			// výška pod číslem
			QFont f3 = f;
			f3.setBold( false );
			drawTextCC( gl, cx, cy, it.text3, f3, it.color3, x, y - lineH, bk );
		}
	}
}
