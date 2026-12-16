#include "DrawTool.h"
#include "Perf.h"
#include "NorthData.h"
#include "CloudLinesV15.h"
#include "RezLine.h"
#include "RezLayer.h"

#include "ccGLWindowInterface.h"
#include "ccGuiParameters.h"
#include "ccMainAppInterface.h"

#include <ccGenericPointCloud.h>
#include <ccHObjectCaster.h>
#include <ccPointCloud.h>
#include <ccPolyline.h>

#include <array>
#include <climits>
#include <map>
#include <set>

#include <QApplication>
#include <QMessageBox>
#include <QElapsedTimer>
#include <QClipboard>
#include <QColor>
#include <QCursor>
#include <QFile>
#include <QFileInfo>
#include <QInputDialog>
#include <QRegularExpression>
#include <QDialog>
#include <QTextBrowser>
#include <QMainWindow>
#include <QVBoxLayout>
#include <QMap>
#include <QSettings>
#include <QTextCodec>
#include <QTextStream>
#include <QRegExp>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
	constexpr double SnapPixels = 10.0; //!< dosah uchopení v pixelech
	constexpr double PickPixels = 5.0;  //!< dosah výběru čáry
	constexpr double PickBoxPixels = 4.0; //!< polovina čtverečku v kurzoru
	constexpr int ClickTolerance = 4;   //!< max. posun myši, aby šlo o kliknutí
	constexpr double CrossPixels = 45.0; //!< ramena nitkového kříže
	constexpr double RadToDeg = 57.29577951308232;

	double dist( const CCVector2d& a, const CCVector2d& b )
	{
		return ( a - b ).norm();
	}

	//! nejbližší bod úsečky AB k bodu P
	CCVector2d closestOnSegment( const CCVector2d& A, const CCVector2d& B, const CCVector2d& P )
	{
		const CCVector2d AB = B - A;
		const double l2 = AB.norm2();
		if ( l2 <= 0.0 )
		{
			return A;
		}
		double t = ( P - A ).dot( AB ) / l2;
		t = std::max( 0.0, std::min( 1.0, t ) );
		return A + AB * t;
	}

	//! průsečík úseček (true, pokud se protínají)
	bool segmentIntersection( const CCVector2d& A, const CCVector2d& B, const CCVector2d& C, const CCVector2d& D, CCVector2d& I )
	{
		const CCVector2d r = B - A;
		const CCVector2d s = D - C;
		const double den = r.x * s.y - r.y * s.x;
		if ( std::abs( den ) < 1e-12 )
		{
			return false;
		}
		const CCVector2d q = C - A;
		const double t = ( q.x * s.y - q.y * s.x ) / den;
		const double u = ( q.x * r.y - q.y * r.x ) / den;
		const double eps = 1e-9;
		if ( t < -eps || t > 1 + eps || u < -eps || u > 1 + eps )
		{
			return false;
		}
		I = A + r * t;
		return true;
	}

	//! průsečík přímek (true, pokud nejsou rovnoběžné)
	bool lineIntersection( const CCVector2d& A, const CCVector2d& B, const CCVector2d& C, const CCVector2d& D, CCVector2d& I )
	{
		const CCVector2d r = B - A;
		const CCVector2d s = D - C;
		const double den = r.x * s.y - r.y * s.x;
		if ( std::abs( den ) < 1e-12 * std::max( 1.0, r.norm() * s.norm() ) )
		{
			return false;
		}
		const CCVector2d q = C - A;
		const double t = ( q.x * s.y - q.y * s.x ) / den;
		I = A + r * t;
		return true;
	}

	//! parametr průmětu bodu P na přímku AB (0 = A, 1 = B)
	double paramOn( const CCVector2d& A, const CCVector2d& B, const CCVector2d& P )
	{
		const CCVector2d AB = B - A;
		const double l2 = AB.norm2();
		return l2 > 0.0 ? ( P - A ).dot( AB ) / l2 : 0.0;
	}

	constexpr double TwoPi = 6.283185307179586;

	//! úhel do intervalu (−π, π]
	double wrapPi( double a )
	{
		while ( a > TwoPi / 2 )
			a -= TwoPi;
		while ( a <= -TwoPi / 2 )
			a += TwoPi;
		return a;
	}

	//! kružnice třemi body
	bool circleFrom3( const CCVector2d& A, const CCVector2d& B, const CCVector2d& C, CCVector2d& center )
	{
		const double d = 2.0 * ( A.x * ( B.y - C.y ) + B.x * ( C.y - A.y ) + C.x * ( A.y - B.y ) );
		if ( std::abs( d ) < 1e-12 )
		{
			return false;
		}
		const double a2 = A.norm2();
		const double b2 = B.norm2();
		const double c2 = C.norm2();
		center.x = ( a2 * ( B.y - C.y ) + b2 * ( C.y - A.y ) + c2 * ( A.y - B.y ) ) / d;
		center.y = ( a2 * ( C.x - B.x ) + b2 * ( A.x - C.x ) + c2 * ( B.x - A.x ) ) / d;
		return true;
	}

	//! oblouk ze začátku S přes M do konce E: střed, poloměr, počáteční úhel a rozsah (+ = proti směru hod. ručiček)
	bool arcFrom3( const CCVector2d& S, const CCVector2d& M, const CCVector2d& E, CCVector2d& C, double& r, double& a0, double& sweep )
	{
		if ( !circleFrom3( S, M, E, C ) )
		{
			return false;
		}
		r = ( S - C ).norm();
		a0 = std::atan2( S.y - C.y, S.x - C.x );
		auto ccw = [a0]( double a )
		{
			double d = std::fmod( a - a0, TwoPi );
			if ( d < 0 )
				d += TwoPi;
			return d;
		};
		const double dm = ccw( std::atan2( M.y - C.y, M.x - C.x ) );
		const double de = ccw( std::atan2( E.y - C.y, E.x - C.x ) );
		sweep = ( dm <= de ) ? de : de - TwoPi;
		return true;
	}

	//! průsečíky přímky A–B (neomezené) s kružnicí
	std::vector<CCVector2d> circleLineHits( const CCVector2d& c, double r, const CCVector2d& A, const CCVector2d& B )
	{
		std::vector<CCVector2d> out;
		CCVector2d d = B - A;
		const double L = d.norm();
		if ( L < 1e-12 )
			return out;
		d = d / L;
		const CCVector2d f = A - c;
		const double b = f.dot( d );
		const double cc = f.norm2() - r * r;
		const double disc = b * b - cc;
		if ( disc < 0 )
			return out;
		const double sq = std::sqrt( disc );
		out.push_back( A + d * ( -b - sq ) );
		if ( sq > 1e-12 )
			out.push_back( A + d * ( -b + sq ) );
		return out;
	}

	//! průsečíky dvou kružnic
	std::vector<CCVector2d> circleCircleHits( const CCVector2d& c1, double r1, const CCVector2d& c2, double r2 )
	{
		std::vector<CCVector2d> out;
		const CCVector2d d = c2 - c1;
		const double D = d.norm();
		if ( D < 1e-12 || D > r1 + r2 || D < std::abs( r1 - r2 ) )
			return out;
		const double a = ( r1 * r1 - r2 * r2 + D * D ) / ( 2 * D );
		const double h = std::sqrt( std::max( 0.0, r1 * r1 - a * a ) );
		const CCVector2d P = c1 + d * ( a / D );
		const CCVector2d n( -d.y / D, d.x / D );
		out.push_back( P + n * h );
		if ( h > 1e-12 )
			out.push_back( P - n * h );
		return out;
	}

	ccColor::Rgb toRgb( const QColor& c )
	{
		return ccColor::Rgb( static_cast<ColorCompType>( c.red() ), static_cast<ColorCompType>( c.green() ), static_cast<ColorCompType>( c.blue() ) );
	}

	QString snapName( DrawTool::SnapType t )
	{
		switch ( t )
		{
		case DrawTool::SnapType::End:
			return QStringLiteral( "konec" );
		case DrawTool::SnapType::Mid:
			return QStringLiteral( "střed" );
		case DrawTool::SnapType::Intersection:
			return QStringLiteral( "průsečík" );
		case DrawTool::SnapType::OnLine:
			return QStringLiteral( "na čáře" );
		default:
			return QString();
		}
	}

	QString num( double v )
	{
		return QString::number( v, 'f', 3 ).replace( '.', ',' );
	}

	//! číslice horní řady klávesnice podle fyzické klávesy (CZ i EN rozložení), jinak -1
	int topRowDigit( const QKeyEvent* e )
	{
		if ( e->modifiers() & ( Qt::KeypadModifier | Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier ) )
		{
			return -1;
		}
#ifdef Q_OS_WIN
		const quint32 vk = e->nativeVirtualKey();
		if ( vk >= 0x30 && vk <= 0x39 )
		{
			return static_cast<int>( vk - 0x30 );
		}
		return -1;
#else
		// X11: kódy kláves 10–19 = horní řada 1 … 0
		const quint32 sc = e->nativeScanCode();
		if ( sc >= 10 && sc <= 19 )
		{
			return sc == 19 ? 0 : static_cast<int>( sc - 9 );
		}
		const int k = e->key();
		if ( sc == 0 && k >= Qt::Key_0 && k <= Qt::Key_9 )
		{
			return k - Qt::Key_0;
		}
		return -1;
#endif
	}

	//! vyskakovací menu jako v MicroStationu: položky se volí klávesou horní řady (1 … 0, Q)
	class KeyMenu : public QMenu
	{
	public:
		using QMenu::QMenu;
		std::vector<std::pair<int, QAction*>> keys; //!< číslice (0–9) nebo Qt::Key_Q → akce

	protected:
		bool event( QEvent* ev ) override
		{
			// klávesy menu nesmí sebrat zkratky CloudCompare
			if ( ev->type() == QEvent::ShortcutOverride )
			{
				ev->accept();
				return true;
			}
			return QMenu::event( ev );
		}
		void keyPressEvent( QKeyEvent* e ) override
		{
			int code = topRowDigit( e );
			if ( code < 0 && ( e->modifiers() & Qt::KeypadModifier ) && e->key() >= Qt::Key_0 && e->key() <= Qt::Key_9 )
			{
				code = e->key() - Qt::Key_0;
			}
			if ( code < 0 && e->key() >= Qt::Key_A && e->key() <= Qt::Key_Z )
			{
				code = e->key();
			}
			if ( code >= 0 )
			{
				for ( const auto& k : keys )
				{
					if ( k.first == code )
					{
						if ( k.second->isEnabled() )
						{
							QAction* a = k.second;
							close();
							a->trigger();
						}
						return;
					}
				}
				return;
			}
			QMenu::keyPressEvent( e );
		}
	};

	CCVector3 v3( const CCVector2d& p, double z )
	{
		return CCVector3( static_cast<PointCoordinateType>( p.x ), static_cast<PointCoordinateType>( p.y ), static_cast<PointCoordinateType>( z ) );
	}

	ccPolyline* make2DPolyline( ccPointCloud*& verts, unsigned count, const ccColor::Rgb& col, PointCoordinateType width )
	{
		verts = new ccPointCloud( "preview vertices" );
		verts->reserve( count );
		for ( unsigned i = 0; i < count; ++i )
		{
			verts->addPoint( CCVector3( 0, 0, 0 ) );
		}
		auto* poly = new ccPolyline( verts );
		poly->addChild( verts );
		poly->addPointIndex( 0, count );
		poly->set2DMode( true );
		poly->setForeground( true );
		poly->setWidth( width );
		poly->showColors( true );
		poly->setColor( col );
		poly->setEnabled( false );
		return poly;
	}

	void setVertex( ccPointCloud* verts, unsigned i, const CCVector3& P )
	{
		*const_cast<CCVector3*>( verts->getPointPersistentPtr( i ) ) = P;
	}
}

DrawTool::DrawTool( ccMainAppInterface* app, QObject* parent )
	: QObject( parent )
	, m_app( app )
{
	// trasování: bod se „získá“, když na něm kurzor chvíli stojí
	m_hoverTimer = new QTimer( this );
	m_hoverTimer->setSingleShot( true );
	m_hoverTimer->setInterval( 450 );
	connect( m_hoverTimer, &QTimer::timeout, this, &DrawTool::onHoverTimeout );
	// výška bodu pod kurzorem: po krátkém klidu myši
	m_probeTimer = new QTimer( this );
	m_probeTimer->setSingleShot( true );
	m_probeTimer->setInterval( 120 );
	connect( m_probeTimer, &QTimer::timeout, this, [this]()
	{
		if ( !m_probeOn || !m_probeFunc || !m_win )
		{
			return;
		}
		CCVector3d P;
		QString t;
		m_probeHas = m_probeFunc( m_mousePos, P, t );
		if ( m_probeHas )
		{
			m_probeP = P;
			m_probeText = t;
		}
		updateTip(); // náhled (dočasné položky) včetně výšky bodu
		redrawOverlay();
	} );
	QSettings st;
	m_arcMethod = std::max( 0, std::min( 2, st.value( QStringLiteral( "qRezy/arcMethod" ), 0 ).toInt() ) );
	m_clGap = st.value( QStringLiteral( "qRezy/clGap" ), 0.10 ).toDouble();
	m_clTol = st.value( QStringLiteral( "qRezy/clTol" ), 0.02 ).toDouble();
	m_clReach = st.value( QStringLiteral( "qRezy/clReach" ), 0.05 ).toDouble();
	m_clSquare = st.value( QStringLiteral( "qRezy/clSquare" ), true ).toBool();
	m_kotaFmt = std::max( 0, std::min( 2, st.value( QStringLiteral( "qRezy/kotaFormat" ), 0 ).toInt() ) );
	m_kotaScale = std::max( 1, st.value( QStringLiteral( "qRezy/kotaScale" ), 70 ).toInt() );
	m_dimOrient = std::max( 0, std::min( 2, st.value( QStringLiteral( "qRezy/dimOrient" ), 0 ).toInt() ) );
	m_dimRound = std::max( 1, st.value( QStringLiteral( "qRezy/dimRound" ), 10 ).toInt() );
	m_dimTextManual = st.value( QStringLiteral( "qRezy/dimTextManual" ), false ).toBool();
	m_showHeights = st.value( QStringLiteral( "qRezy/ptHeights" ), true ).toBool();
	m_heightFmt = st.value( QStringLiteral( "qRezy/ptHeightFmt" ), 0 ).toInt();
	m_snapMask = st.value( QStringLiteral( "qRezy/snapMask" ), int( SnapAll ) ).toInt() & SnapAll;
	m_snapOn = st.value( QStringLiteral( "qRezy/snapOn" ), true ).toBool();
	m_lineLayerOn = st.value( QStringLiteral( "qRezy/lineLayer" ), true ).toBool();
	m_category = Drawing::layerIdAt( 0 );
}

DrawTool::~DrawTool()
{
	stop();
	for ( UndoItem& u : m_undo )
	{
		for ( Action& a : u )
		{
			if ( a.kind == Action::Remove && a.poly && !a.poly->getParent() )
			{
				delete a.poly;
			}
		}
	}
}

void DrawTool::setCloud( ccGenericPointCloud* cloud )
{
	if ( !cloud )
	{
		return;
	}
	if ( m_win && m_cloudID != cloud->getUniqueID() )
	{
		unparkLines(); // jiné mračno = jiná skupina výkresu
	}
	m_cloudID = cloud->getUniqueID();
	m_shift = cloud->getGlobalShift();
	m_scale = cloud->getGlobalScale();
	m_planFront = cloud->getOwnBB().maxCorner().z + 1.0;
	if ( m_frame.plan )
	{
		const double z = m_frame.O.z;
		const int id = m_frame.viewId;
		m_frame = DrawFrame();
		m_frame.viewId = id;
		m_frame.O.z = z;
		m_frame.front = m_planFront - z;
		m_frame.back = m_frame.front;
	}
}

bool DrawTool::start( ccGenericPointCloud* cloud )
{
	if ( !m_app || !cloud )
	{
		return false;
	}
	ccGLWindowInterface* win = m_app->getActiveGLWindow();
	if ( !win )
	{
		return false;
	}
	if ( m_win )
	{
		stop();
	}

	m_win = win;
	m_winObject = win->asQObject();
	// čáry půdorysu kreslíme nad mračnem, aby je v pohledu shora nic nezakrylo
	setCloud( cloud );

	m_savedInteraction = static_cast<int>( win->getInteractionMode() );
	win->setPickingMode( ccGLWindowInterface::NO_PICKING );
	win->setInteractionMode( ccGLWindowInterface::INTERACT_PAN
	                       | ccGLWindowInterface::INTERACT_ZOOM_CAMERA
	                       | ccGLWindowInterface::INTERACT_2D_ITEMS
	                       | ccGLWindowInterface::INTERACT_SIG_MOUSE_MOVED );
	win->setWindowCursor( Qt::CrossCursor );


	m_winObject->installEventFilter( this );
	if ( QWidget* w = qobject_cast<QWidget*>( m_winObject ) )
	{
		w->setFocus();
	}
	if ( m_lineLayerOn )
	{
		ensureParkWin(); // odstavné okno pro rychlé kreslení čar vytvořit hned (ne uprostřed kreslení)
	}
	m_layer = new RezLayer;
	m_layer->setDisplay( m_win );
	m_win->addToOwnDB( m_layer );
	m_layer->linesGroup = [this]() { return drawingGroup( false ); };

	drawingGroup( true );
	updateLineVisibility();
	resetTool();
	return true;
}

void DrawTool::setFrame( const DrawFrame& f )
{
	m_frame = f;
	m_clPrev = nullptr;
	if ( m_frame.plan )
	{
		m_frame.front = m_planFront - m_frame.O.z;
		m_frame.back = m_frame.front;
	}
	if ( m_mode == Mode::RotateView && !m_frame.plan )
	{
		m_mode = Mode::Line;
		Q_EMIT modeChanged( m_mode );
	}
	updateLineVisibility();
	rebuildViewRef();
	resetTool();
	redraw3D();
}

void DrawTool::updatePointRange( const DrawFrame& f )
{
	if ( f.viewId != m_frame.viewId || f.plan != m_frame.plan )
	{
		return;
	}
	m_frame.ptMin = f.ptMin;
	m_frame.ptMax = f.ptMax;
	refreshLayer();
	redraw3D();
}

void DrawTool::setPlanHeight( double zLocal )
{
	if ( !m_frame.plan )
	{
		return;
	}
	m_frame.O.z = zLocal;
	m_frame.front = m_planFront - zLocal;
	m_frame.back = m_frame.front;
}

void DrawTool::updateLineVisibility()
{
	PerfScope perf_( "updateLineVisibility" );
	ccHObject* group = drawingGroup( false );
	if ( !group )
	{
		return;
	}
	for ( unsigned i = 0; i < group->getChildrenNumber(); ++i )
	{
		ccHObject* ch = group->getChild( i );
		if ( !ch->isA( CC_TYPES::POLY_LINE ) )
		{
			continue;
		}
		const int view = ch->hasMetaData( Drawing::MetaView ) ? ch->getMetaData( Drawing::MetaView ).toInt() : 0;
		// -1 = čára definice řezu (vidět jen v půdorysu)
		const bool isRef = m_frame.plan && m_refView >= 0 && view == m_refView && view != m_frame.viewId;
		const bool on = ( view == m_frame.viewId ) || ( view == -1 && m_frame.plan ) || isRef;
		ch->setEnabled( on && !( isRef && isText( ch ) ) && !layerHidden( ch ) );
		// referenční patro šedě (nebo barevně)
		auto* poly = static_cast<ccPolyline*>( ch );
		if ( isRef && !m_planRefColor )
		{
			poly->setTempColor( ccColor::Rgb( 125, 125, 125 ), true );
		}
		else if ( poly->isColorOverridden() )
		{
			poly->enableTempColor( false );
		}
	}
}

void DrawTool::stop()
{
	if ( !m_win )
	{
		return;
	}
	select( nullptr );
	if ( m_winObject )
	{
		m_winObject->removeEventFilter( this );
	}
	unparkLines();
	clearOverlayPool();
	if ( m_layer )
	{
		m_win->removeFromOwnDB( m_layer );
		delete m_layer;
		m_layer = nullptr;
	}
	m_hoverTimer->stop();
	m_acquired.clear();
	m_acqDirs.clear();
	m_win->setInteractionMode( static_cast<ccGLWindowInterface::INTERACTION_FLAGS>( m_savedInteraction ) );
	m_win->setPickingMode( ccGLWindowInterface::DEFAULT_PICKING );
	m_win->setWindowCursor( Qt::ArrowCursor );
	m_win->redraw();
	m_win = nullptr;
	m_winObject = nullptr;
	m_chain.clear();
	Q_EMIT statusChanged( QStringLiteral( "Kreslení vypnuto" ) );
}

void DrawTool::setCategory( int cat )
{
	m_category = Drawing::layerById( cat ) ? cat : Drawing::layerIdAt( 0 );
	pruneSelection();
	if ( !m_selSet.empty() )
	{
		// změna hladiny vybraných čar
		UndoItem u;
		for ( ccPolyline* p : m_selSet )
		{
			int c0;
			bool h0;
			if ( lineAttrs( p, c0, h0 ) && c0 != m_category )
			{
				Action a;
				a.kind = Action::Attr;
				a.id = p->getUniqueID();
				a.cat = c0;
				a.hidden = h0;
				u.push_back( a );
				applyLook( p, m_category, h0 );
			}
		}
		pushUndo( std::move( u ) );
		redraw3D();
	}
	updateTip();
	updateStatus();
	Q_EMIT categoryChanged( m_category );
	m_lastSelCat = -12345;
	emitSelCategory();
}

void DrawTool::setHidden( bool hidden )
{
	m_hidden = hidden;
	pruneSelection();
	if ( !m_selSet.empty() )
	{
		// zakrytí vybraných čar
		UndoItem u;
		for ( ccPolyline* p : m_selSet )
		{
			int c0;
			bool h0;
			if ( lineAttrs( p, c0, h0 ) && h0 != hidden )
			{
				Action a;
				a.kind = Action::Attr;
				a.id = p->getUniqueID();
				a.cat = c0;
				a.hidden = h0;
				u.push_back( a );
				applyLook( p, c0, hidden );
			}
		}
		pushUndo( std::move( u ) );
		redraw3D();
	}
	updateTip();
	updateStatus();
	Q_EMIT hiddenChanged( m_hidden );
}

void DrawTool::setMode( Mode m )
{
	if ( m != Mode::SectionDef && m != m_mode && m_secReturn == 0 )
	{
		m_doorPend = false; // jiný nástroj = okno / dveře / místnost už na výšku nečekají
		m_doorHeightTx = nullptr;
	}
	m_secReturn = 0; // jiný nástroj = pomocný řez pro popis místnosti / okno se už nezadává
	pruneSelection();
	if ( m == Mode::Delete && !m_selSet.empty() )
	{
		// s výběrem se maže hned, nástroj se nemění
		deleteSelection();
		Q_EMIT modeChanged( m_mode );
		return;
	}
	if ( m_mode != Mode::RotateView && m_mode != Mode::SectionDef )
	{
		m_prevMode = m_mode;
	}
	m_mode = m;
	// výběr zůstává jen pro výběr, přesun a kopii
	if ( m != Mode::Select && m != Mode::Move && m != Mode::Copy && m != Mode::Rotate && m != Mode::ExtendTo )
	{
		setSelection( {} );
	}
	resetTool();
	if ( m == Mode::ExtendTo && !m_selSet.empty() )
	{
		m_step = 1; // čáry už vybrané → rovnou cílová čára
		updateTip();
		updateStatus();
	}
	if ( ( m == Mode::Move || m == Mode::Copy || m == Mode::Rotate ) && !m_selSet.empty() )
	{
		m_step = 1; // rovnou výchozí bod
		updateTip();
		updateStatus();
	}
	Q_EMIT modeChanged( m );
	if ( m == Mode::CloudBatch )
	{
		QTimer::singleShot( 0, this, [this]()
		{
			if ( m_mode == Mode::CloudBatch )
			{
				detectBatch();
				updateTip();
				updateStatus();
				redraw2D();
			}
		} );
	}
}

void DrawTool::startSectionDef( int kind )
{
	m_defKind = kind;
	setMode( Mode::SectionDef );
}

void DrawTool::setTracking( bool on )
{
	m_trackingOn = on;
	m_acquired.clear();
	m_acqDirs.clear();
	updateTip();
	updateStatus();
	redraw2D();
	Q_EMIT trackingChanged( on );
}

void DrawTool::setOrtho( bool on )
{
	m_ortho = on;
	updateTip();
	updateStatus();
	Q_EMIT orthoChanged( on );
}

void DrawTool::setArcMethod( int m )
{
	m_arcMethod = std::max( 0, std::min( 2, m ) );
	QSettings().setValue( QStringLiteral( "qRezy/arcMethod" ), m_arcMethod );
	if ( m_mode == Mode::Arc )
	{
		resetTool();
	}
}

void DrawTool::setCloudLineParams( double gap, double tol, bool square, double reach )
{
	m_clReach = reach;
	m_clGap = gap;
	m_clTol = tol;
	m_clSquare = square;
}

void DrawTool::resetTool()
{
	m_arcPts.clear();
	m_arcSweep = 0.0;
	m_perpLock = false;
	m_clHas = false;
	m_clJoins.clear();
	m_clBatch.clear();
	m_chain.clear();
	m_typed.clear();
	m_step = 0;
	m_measDone = false;
	m_dimChain = false;
	m_dimWaitText = false;
	m_acquired.clear();
	m_acqDirs.clear();
	select( nullptr );
	updateTip();
	updateStatus();
	redraw2D();
}

// ---------------------------------------------------------------- souřadnice

double DrawTool::viewAngle() const
{
	if ( !m_win )
	{
		return 0.0;
	}
	// 1. řádek matice pohledu = směr osy X obrazovky ve světě, vyjádřený v rovině kreslení
	const double* m = m_win->getBaseViewMat().data();
	const CCVector3d sx( m[0], m[4], m[8] );
	return std::atan2( sx.dot( m_frame.V ), sx.dot( m_frame.U ) );
}

CCVector3d DrawTool::toGlobal( const CCVector2d& local ) const
{
	return CCVector3d( local.x / m_scale - m_shift.x, local.y / m_scale - m_shift.y, 0.0 );
}

double DrawTool::pixelSize() const
{
	return m_win ? m_win->computeActualPixelSize() : 1.0;
}

bool DrawTool::screenToLocal( const QPoint& pos, CCVector2d& out ) const
{
	if ( !m_win )
	{
		return false;
	}
	ccGLCameraParameters camera;
	m_win->getGLCameraParameters( camera );
	const QPointF p = m_win->toCornerGLCoordinates( pos.x(), pos.y() );
	CCVector3d P3;
	if ( !camera.unproject( CCVector3d( p.x(), p.y(), 0.5 ), P3 ) )
	{
		return false;
	}
	out = m_frame.toUV( P3 );
	return true;
}

bool DrawTool::localToScreen( const CCVector2d& P, CCVector2d& centered ) const
{
	if ( !m_win )
	{
		return false;
	}
	ccGLCameraParameters camera;
	m_win->getGLCameraParameters( camera );
	CCVector3d S;
	if ( !camera.project( m_frame.to3D( P ), S ) )
	{
		return false;
	}
	centered = CCVector2d( S.x - camera.viewport[2] / 2.0, S.y - camera.viewport[3] / 2.0 );
	return true;
}

// ---------------------------------------------------------------- výkres

ccHObject* DrawTool::drawingGroup( bool create )
{
	if ( !m_app || !m_app->dbRootObject() )
	{
		return nullptr;
	}
	ccHObject* root = m_app->dbRootObject();
	// skupina je pod mračnem, aby se uložila s projektem a měla stejný posun souřadnic
	ccHObject* cloudObj = m_cloudID ? root->find( m_cloudID ) : nullptr;
	ccHObject* parent = cloudObj ? cloudObj : root;
	for ( unsigned i = 0; i < parent->getChildrenNumber(); ++i )
	{
		ccHObject* ch = parent->getChild( i );
		if ( ch->isA( CC_TYPES::HIERARCHY_OBJECT ) && ch->getName() == Drawing::GroupName )
		{
			return ch;
		}
	}
	if ( !create )
	{
		return nullptr;
	}
	auto* group = new ccHObject( Drawing::GroupName );
	parent->addChild( group );
	m_app->addToDB( group, false, true, false, false );
	return group;
}

std::vector<DrawTool::Segment> DrawTool::collectSegments() const
{
	// během jednoho pohybu myši se výkres nemění → seznam jen jednou (uchopení, trasování, vodicí čáry)
	if ( m_segCacheOn && m_segCacheValid )
	{
		return m_segCache;
	}
	// mezi pohyby myši se výkres nemění → seznam z paměti, dokud se nezmění výkres / pohled / reference
	const quint64 key = segKey();
	if ( m_persValid && key == m_persKey )
	{
		if ( m_segCacheOn )
		{
			m_segCache = m_persSegs;
			m_segCacheValid = true;
		}
		return m_persSegs;
	}
	PerfScope perf_( "collectSegments" );
	std::vector<Segment> segs;
	ccHObject* group = const_cast<DrawTool*>( this )->drawingGroup( false );
	if ( !group )
	{
		return segs;
	}
	for ( unsigned i = 0; i < group->getChildrenNumber(); ++i )
	{
		ccHObject* ch = group->getChild( i );
		if ( !ch->isA( CC_TYPES::POLY_LINE ) )
		{
			continue;
		}
		const int view = ch->hasMetaData( Drawing::MetaView ) ? ch->getMetaData( Drawing::MetaView ).toInt() : 0;
		const bool ref = m_frame.plan && m_refSnap && m_refView >= 0 && view == m_refView && view != m_frame.viewId && !isText( ch );
		if ( ( view != m_frame.viewId && !ref ) || layerHidden( ch ) )
		{
			continue;
		}
		auto* poly = static_cast<ccPolyline*>( ch );
		const unsigned n = poly->size();
		const bool arc = isArc( poly );
		for ( unsigned k = 0; k + 1 < n; ++k )
		{
			const CCVector3* A = poly->getPoint( k );
			const CCVector3* B = poly->getPoint( k + 1 );
			segs.push_back( { m_frame.toUV( CCVector3d::fromArray( A->u ) ), m_frame.toUV( CCVector3d::fromArray( B->u ) ), poly, ref, arc, false, ref ? SegRef : SegDrawing } );
		}
		// délková kóta: vynášecí a kótovací čára jen pro uchopení a trasování (zarážky ne) – navázat se stejným odsazením
		if ( !ref && isDim( poly ) )
		{
			const KotaGeom g = dimGeom( poly );
			const size_t nSeg = g.segs.size() / 2;
			for ( size_t k = 0; k + 2 < nSeg; ++k ) // poslední 2 úseky = zarážky
			{
				segs.push_back( { m_frame.toUV( g.segs[2 * k] ), m_frame.toUV( g.segs[2 * k + 1] ), nullptr, true, false, false, SegDim } );
			}
		}
	}
	// pohled: uchopení na promítnutý půdorys a vodicí čáry (jen uchopení, nejdou upravovat)
	if ( !m_frame.plan && m_refSnap )
	{
		for ( const ViewRefSeg& s : m_viewRef )
		{
			segs.push_back( { s.a, s.b, nullptr, true, false, false, SegRef } );
		}
		for ( const CCVector2d& g : m_viewRefGuideU )
		{
			segs.push_back( { g, CCVector2d( g.x, m_viewRefGuideTop ), nullptr, true, false, true, SegGuide } );
		}
		for ( const ViewRef2Seg& s : m_viewRef2 )
		{
			segs.push_back( { s.a, s.b, nullptr, true, false, false, s.cat == -1 ? SegRoomLevel : SegRef } );
		}
		for ( const HGuide& h : m_viewRefHGuides )
		{
			segs.push_back( { CCVector2d( h.u0, h.v ), CCVector2d( h.u1, h.v ), nullptr, true, false, true, SegGuide } );
		}
	}
	m_persSegs = segs;
	m_persKey = key;
	m_persValid = true;
	if ( m_segCacheOn )
	{
		m_segCache = segs;
		m_segCacheValid = true;
	}
	return segs;
}

quint64 DrawTool::segKey() const
{
	// otisk všeho, na čem seznam úseček závisí (výkres = m_drawVersion, pohled, reference, vodicí čáry)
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
	mix( &m_drawVersion, sizeof( m_drawVersion ) );
	mix( &m_frame.viewId, sizeof( m_frame.viewId ) );
	const int pl = m_frame.plan ? 1 : 0;
	mix( &pl, sizeof( pl ) );
	mix( m_frame.O.u, 3 * sizeof( double ) );
	mix( m_frame.U.u, 3 * sizeof( double ) );
	mix( m_frame.V.u, 3 * sizeof( double ) );
	const int rs = m_refSnap ? 1 : 0;
	mix( &rs, sizeof( rs ) );
	mix( &m_refView, sizeof( m_refView ) );
	const size_t n1 = m_viewRef.size(), n2 = m_viewRef2.size(), n3 = m_viewRefGuideU.size(), n4 = m_viewRefHGuides.size();
	mix( &n1, sizeof( n1 ) );
	mix( &n2, sizeof( n2 ) );
	mix( &n3, sizeof( n3 ) );
	mix( &n4, sizeof( n4 ) );
	mix( &m_viewRefGuideTop, sizeof( m_viewRefGuideTop ) );
	ccHObject* group = const_cast<DrawTool*>( this )->drawingGroup( false );
	const unsigned nc = group ? group->getChildrenNumber() : 0u;
	mix( &nc, sizeof( nc ) );
	const void* gp = group;
	mix( &gp, sizeof( gp ) );
	return h;
}

bool DrawTool::lineExists( ccPolyline* poly ) const
{
	ccHObject* group = const_cast<DrawTool*>( this )->drawingGroup( false );
	return poly && group && group->getChildIndex( poly ) >= 0;
}

bool DrawTool::lineEnds( ccPolyline* poly, CCVector2d& a, CCVector2d& b ) const
{
	if ( !lineExists( poly ) || poly->size() < 2 )
	{
		return false;
	}
	const CCVector3* A = poly->getPoint( 0 );
	const CCVector3* B = poly->getPoint( poly->size() - 1 );
	a = m_frame.toUV( CCVector3d::fromArray( A->u ) );
	b = m_frame.toUV( CCVector3d::fromArray( B->u ) );
	return true;
}

// odhad délky textu písmem romans se šířkou 0,5 × výška (jako výstup DGN), h = výška písma
static double romansAdvance( const QString& s, double h )
{
	double w = 0.0;
	for ( const QChar c : s )
	{
		double k = 0.45;
		if ( c.isDigit() )
			k = 0.476;
		else if ( c == '.' || c == ',' || c == ':' || c == ';' || c == '\'' )
			k = 0.24;
		else if ( c == ' ' )
			k = 0.38;
		else if ( c == 'i' || c == 'l' || c == 'j' || c == 'I' || c == '!' || c == '|' )
			k = 0.22;
		else if ( c == 'm' || c == 'w' || c == 'M' || c == 'W' )
			k = 0.62;
		else if ( c == '+' || c == '-' || c == QChar( 0x00B1 ) || c == '=' )
			k = 0.62;
		else if ( c == '(' || c == ')' || c == '[' || c == ']' )
			k = 0.33;
		else if ( c.isUpper() )
			k = 0.5;
		w += k * h;
	}
	return w;
}

std::array<CCVector2d, 4> DrawTool::textCorners( ccPolyline* poly, const CCVector2d& O ) const
{
	// obdélník písmen od počátku doprava a nahoru (výška aspoň 11 px jako RezLayer)
	const double th = std::max( poly->hasMetaData( "qRezy.textHL" ) ? poly->getMetaData( "qRezy.textHL" ).toDouble()
	                                                                  : QSettings().value( QStringLiteral( "qRezy/userTextHeight" ), 0.125 ).toDouble() * m_scale,
	                            11.0 / 1.35 * pixelSize() );
	CCVector2d upv( 0.0, 1.0 );
	if ( poly->hasMetaData( "qRezy.textAng" ) )
	{
		const double a = poly->getMetaData( "qRezy.textAng" ).toDouble();
		upv = CCVector2d( -std::sin( a ), std::cos( a ) );
	}
	else if ( m_frame.plan )
	{
		const double a = viewAngle();
		upv = CCVector2d( -std::sin( a ), std::cos( a ) );
	}
	const CCVector2d rightv( upv.y, -upv.x );
	const double w = std::max( 0.4 * th, romansAdvance( poly->getMetaData( "qRezy.text" ).toString(), th ) );
	const double h = th * 1.2;
	return { O, O + rightv * w, O + rightv * w + upv * h, O + upv * h };
}

ccPolyline* DrawTool::pickLine( const QPoint& pos, CCVector2d* clicked ) const
{
	CCVector2d P;
	if ( !screenToLocal( pos, P ) )
	{
		return nullptr;
	}
	const double tol = PickPixels * pixelSize();
	ccPolyline* best = nullptr;
	double bestD = tol;
	for ( const Segment& s : collectSegments() )
	{
		if ( s.ref )
		{
			continue; // referenční patro nejde upravovat
		}
		const double d = dist( closestOnSegment( s.a, s.b, P ), P );
		if ( d < bestD )
		{
			bestD = d;
			best = s.poly;
		}
		if ( s.poly && isText( s.poly ) && !isSymbol( s.poly ) && s.poly != best )
		{
			// text: klik kamkoli na písmena (obdélník od počátku doprava a nahoru)
			// výška na obrazovce: skutečná, ale aspoň 11 px (jako RezLayer)
			const double th = std::max( QSettings().value( QStringLiteral( "qRezy/userTextHeight" ), 0.125 ).toDouble() * m_scale, 11.0 / 1.35 * pixelSize() );
			CCVector2d upv( 0.0, 1.0 );
			if ( s.poly->hasMetaData( "qRezy.textAng" ) )
			{
				const double a = s.poly->getMetaData( "qRezy.textAng" ).toDouble();
				upv = CCVector2d( -std::sin( a ), std::cos( a ) );
			}
			else if ( m_frame.plan )
			{
				const double a = viewAngle();
				upv = CCVector2d( -std::sin( a ), std::cos( a ) );
			}
			const CCVector2d rightv( upv.y, -upv.x );
			const double w = std::max( 1, s.poly->getMetaData( "qRezy.text" ).toString().size() ) * 0.75 * th;
			const CCVector2d q = P - s.a;
			const double tol = ClickTolerance * pixelSize();
			const double x = q.dot( rightv );
			const double y = q.dot( upv );
			if ( x >= -tol && x <= w + tol && y >= -tol && y <= th * 1.2 + tol )
			{
				bestD = 0.0;
				best = s.poly;
			}
		}
		if ( isSymbol( s.poly ) && s.poly != best )
		{
			// kóta: klik na kteroukoli čáru značky
			const KotaGeom g = symGeom( s.poly );
			for ( size_t k = 0; k + 1 < g.segs.size(); k += 2 )
			{
				const double dk = dist( closestOnSegment( m_frame.toUV( g.segs[k] ), m_frame.toUV( g.segs[k + 1] ), P ), P );
				if ( dk < bestD )
				{
					bestD = dk;
					best = s.poly;
				}
			}
		}
	}
	if ( clicked )
	{
		*clicked = P;
	}
	return best;
}

std::vector<ccPolyline*> DrawTool::pickAll( const QPoint& pos ) const
{
	std::vector<ccPolyline*> out;
	CCVector2d P;
	if ( !screenToLocal( pos, P ) )
	{
		return out;
	}
	const double tol = PickPixels * pixelSize();
	std::map<ccPolyline*, double> best;
	auto put = [&best]( ccPolyline* p, double d )
	{
		auto it = best.find( p );
		if ( it == best.end() || d < it->second )
		{
			best[p] = d;
		}
	};
	for ( const Segment& s : collectSegments() )
	{
		if ( s.ref || !s.poly )
		{
			continue;
		}
		if ( isSymbol( s.poly ) )
		{
			const KotaGeom g = symGeom( s.poly );
			for ( size_t k = 0; k + 1 < g.segs.size(); k += 2 )
			{
				const double dk = dist( closestOnSegment( m_frame.toUV( g.segs[k] ), m_frame.toUV( g.segs[k + 1] ), P ), P );
				if ( dk < tol )
				{
					put( s.poly, dk );
				}
			}
			continue;
		}
		if ( isText( s.poly ) )
		{
			const std::array<CCVector2d, 4> c = textCorners( s.poly, s.a );
			const CCVector2d r = c[1] - c[0];
			const CCVector2d u = c[3] - c[0];
			const double x = ( P - c[0] ).dot( r ) / std::max( 1e-12, r.norm2() );
			const double y = ( P - c[0] ).dot( u ) / std::max( 1e-12, u.norm2() );
			if ( x >= 0.0 && x <= 1.0 && y >= 0.0 && y <= 1.0 )
			{
				put( s.poly, 0.0 );
			}
			continue;
		}
		const double d = dist( closestOnSegment( s.a, s.b, P ), P );
		if ( d < tol )
		{
			put( s.poly, d );
		}
	}
	std::vector<std::pair<double, ccPolyline*>> v;
	for ( const auto& kv : best )
	{
		v.emplace_back( kv.second, kv.first );
	}
	std::stable_sort( v.begin(), v.end(), []( const std::pair<double, ccPolyline*>& x, const std::pair<double, ccPolyline*>& y ) { return x.first < y.first; } );
	for ( const auto& e : v )
	{
		out.push_back( e.second );
	}
	return out;
}

CCVector2d DrawTool::snapPoint( const QPoint& pos, SnapType& type ) const
{
	return snapPointMasked( pos, type, m_snapMask, m_snapOn );
}

CCVector2d DrawTool::snapPointMasked( const QPoint& pos, SnapType& type, int mask, bool on ) const
{
	type = SnapType::None;
	CCVector2d P;
	if ( !screenToLocal( pos, P ) )
	{
		return P;
	}

	if ( !on )
	{
		return P; // přichytávání vypnuté (F9) – trasování a Ortho platí dál
	}
	const double tol = SnapPixels * pixelSize();
	// nastavení přichytávání: které čáry (kóty, reference, vodicí, úrovně místností) se berou
	std::vector<Segment> segs;
	{
		const std::vector<Segment>& all = collectSegments();
		segs.reserve( all.size() );
		for ( const Segment& s : all )
		{
			const bool ok = s.kind == SegDrawing || ( s.kind == SegDim && ( mask & SnapDims ) ) || ( s.kind == SegRef && ( mask & SnapRef ) )
			                || ( s.kind == SegGuide && ( mask & SnapGuides ) ) || ( s.kind == SegRoomLevel && ( mask & SnapRoomLevels ) );
			if ( ok )
			{
				segs.push_back( s );
			}
		}
	}

	std::vector<CCVector2d> ends;
	std::vector<CCVector2d> arcCenters; //!< středy oblouků a středy oblouků po délce
	ccPolyline* lastArc = nullptr;
	for ( const Segment& s : segs )
	{
		if ( !s.arc )
		{
			ends.push_back( s.a );
			ends.push_back( s.b );
		}
		else if ( s.poly != lastArc )
		{
			lastArc = s.poly;
			const unsigned n = s.poly->size();
			if ( n >= 3 )
			{
				const CCVector2d A = m_frame.toUV( CCVector3d::fromArray( s.poly->getPoint( 0 )->u ) );
				const CCVector2d M = m_frame.toUV( CCVector3d::fromArray( s.poly->getPoint( n / 2 )->u ) );
				const CCVector2d B = m_frame.toUV( CCVector3d::fromArray( s.poly->getPoint( n - 1 )->u ) );
				ends.push_back( A );
				ends.push_back( B );
				arcCenters.push_back( M );
				CCVector2d C;
				if ( circleFrom3( A, M, B, C ) )
				{
					arcCenters.push_back( C );
				}
			}
		}
	}
	ends.insert( ends.end(), m_chain.begin(), m_chain.end() );
	ends.insert( ends.end(), m_arcPts.begin(), m_arcPts.end() );
	if ( !( mask & SnapEnd ) )
	{
		ends.clear();
	}
	if ( mask & SnapPoints )
	{
		// změřené body: z paměti, dokud se nezmění pohled / body
		const quint64 pk = segKey() ^ ( m_showPoints ? 0x5bd1e995ULL : 0ULL );
		if ( !m_persPtsValid || pk != m_persPtsKey )
		{
			m_persPts = visiblePoints();
			m_persPtsKey = pk;
			m_persPtsValid = true;
		}
		for ( const VisPoint& vp : m_persPts )
		{
			ends.push_back( vp.uv );
		}
	}

	double best = tol;
	CCVector2d bestP = P;

	// 1) konce
	for ( const CCVector2d& E : ends )
	{
		const double d = dist( E, P );
		if ( d < best )
		{
			best = d;
			bestP = E;
			type = SnapType::End;
		}
	}
	if ( type != SnapType::None )
	{
		return bestP;
	}

	std::vector<const Segment*> nearSegs;
	for ( const Segment& s : segs )
	{
		if ( dist( closestOnSegment( s.a, s.b, P ), P ) < tol )
		{
			nearSegs.push_back( &s );
		}
	}

	// 2) průsečíky
	for ( size_t i = 0; ( mask & SnapInt ) && i < nearSegs.size(); ++i )
	{
		for ( size_t j = i + 1; j < nearSegs.size(); ++j )
		{
			CCVector2d I;
			if ( segmentIntersection( nearSegs[i]->a, nearSegs[i]->b, nearSegs[j]->a, nearSegs[j]->b, I ) )
			{
				const double d = dist( I, P );
				if ( d < best )
				{
					best = d;
					bestP = I;
					type = SnapType::Intersection;
				}
			}
		}
	}
	if ( type != SnapType::None )
	{
		return bestP;
	}

	// 3) středy (oblouk: střed kružnice a střed oblouku)
	if ( !( mask & SnapMid ) )
	{
		arcCenters.clear();
	}
	for ( const CCVector2d& M : arcCenters )
	{
		const double d = dist( M, P );
		if ( d < best )
		{
			best = d;
			bestP = M;
			type = SnapType::Mid;
		}
	}
	for ( const Segment* s : nearSegs )
	{
		if ( s->arc || !( mask & SnapMid ) )
		{
			continue;
		}
		const CCVector2d M = ( s->a + s->b ) * 0.5;
		const double d = dist( M, P );
		if ( d < best * 0.6 )
		{
			best = d;
			bestP = M;
			type = SnapType::Mid;
		}
	}
	if ( type != SnapType::None )
	{
		return bestP;
	}

	// 4) na čáře
	best = tol;
	for ( const Segment* s : nearSegs )
	{
		if ( !( mask & SnapOnLine ) )
		{
			break;
		}
		const CCVector2d C = closestOnSegment( s->a, s->b, P );
		const double d = dist( C, P );
		if ( d < best )
		{
			best = d;
			bestP = C;
			type = SnapType::OnLine;
		}
	}
	return bestP;
}

CCVector2d DrawTool::applyOrtho( const CCVector2d& from, const CCVector2d& to ) const
{
	// orto podle natočení pohledu
	const double ang = viewAngle();
	const CCVector2d v = to - from;
	const CCVector2d ax( std::cos( ang ), std::sin( ang ) );
	const CCVector2d ay( -ax.y, ax.x );
	const double px = v.dot( ax );
	const double py = v.dot( ay );
	return ( std::abs( px ) >= std::abs( py ) ) ? from + ax * px : from + ay * py;
}

CCVector2d DrawTool::cursorPoint( const QPoint& pos, SnapType& type, const CCVector2d* orthoFrom, TrackLines* lines ) const
{
	PerfScope perf_( "cursorPoint (přichytávání)" );
	CCVector2d P = snapPoint( pos, type );
	m_perpRefValid = false;
	if ( m_perpLock && orthoFrom && m_mode == Mode::Line )
	{
		// kolmo na předchozí úsek: kurzor jen po kolmici; uchopený bod se promítne na kolmici (pata),
		// průsečík kolmice s trasovací čarou nebo s nakreslenou čarou má přednost
		CCVector2d raw;
		if ( !screenToLocal( pos, raw ) )
		{
			return P;
		}
		const bool fixedSnap = ( type == SnapType::End || type == SnapType::Mid || type == SnapType::Intersection );
		const CCVector2d base = fixedSnap ? P : raw;
		CCVector2d dir = m_perpDir;
		const CCVector2d Pc = *orthoFrom + dir * ( base - *orthoFrom ).dot( dir );
		if ( fixedSnap )
		{
			m_perpRefValid = true;
			m_perpRef = P;
			m_perpRefType = type;
			type = SnapType::None;
			if ( lines )
			{
				lines->push_back( { *orthoFrom, dir } );
			}
			return Pc;
		}
		const double tol = SnapPixels * pixelSize();
		double best = tol;
		bool found = false;
		CCVector2d bestI = Pc;
		CCVector2d bestA;
		CCVector2d bestD;
		if ( m_trackingOn )
		{
			for ( const auto& r : trackRays( nullptr ) )
			{
				if ( std::abs( r.second.dot( dir ) ) > 0.995 )
				{
					continue; // rovnoběžná s kolmicí
				}
				CCVector2d I;
				if ( lineIntersection( *orthoFrom, *orthoFrom + dir, r.first, r.first + r.second, I ) && dist( I, Pc ) < best )
				{
					best = dist( I, Pc );
					bestI = I;
					bestA = r.first;
					bestD = r.second;
					found = true;
				}
			}
		}
		if ( found )
		{
			type = SnapType::None;
			if ( lines )
			{
				lines->push_back( { bestA, bestD } );
				lines->push_back( { *orthoFrom, dir } );
			}
			return bestI;
		}
		type = SnapType::None;
		best = tol;
		for ( const Segment& sg : collectSegments() )
		{
			CCVector2d I;
			if ( lineIntersection( *orthoFrom, *orthoFrom + dir, sg.a, sg.b, I ) )
			{
				const double t = paramOn( sg.a, sg.b, I );
				if ( t >= -1e-9 && t <= 1 + 1e-9 && dist( I, Pc ) < best )
				{
					best = dist( I, Pc );
					bestI = I;
					type = SnapType::Intersection;
				}
			}
		}
		return bestI;
	}
	if ( type == SnapType::End || type == SnapType::Mid || type == SnapType::Intersection )
	{
		return P; // pevné uchopení má přednost
	}
	CCVector2d raw;
	if ( !screenToLocal( pos, raw ) )
	{
		return P;
	}
	const double tol = SnapPixels * pixelSize();
	const double ang = viewAngle();
	const CCVector2d d0( std::cos( ang ), std::sin( ang ) );
	const CCVector2d d1( -d0.y, d0.x );
	const std::vector<Segment> segs = collectSegments();

	// průsečík přímky (A, dir) s nakreslenou úsečkou poblíž bodu Q
	auto lineVsSegments = [&]( const CCVector2d& A, const CCVector2d& dir, const CCVector2d& Q, CCVector2d& out ) -> bool
	{
		double best = tol;
		bool found = false;
		for ( const Segment& s : segs )
		{
			CCVector2d I;
			if ( !lineIntersection( A, A + dir, s.a, s.b, I ) )
			{
				continue;
			}
			const double t = paramOn( s.a, s.b, I );
			if ( t < -1e-9 || t > 1 + 1e-9 )
			{
				continue;
			}
			const double d = dist( I, Q );
			if ( d < best )
			{
				best = d;
				out = I;
				found = true;
			}
		}
		return found;
	};

	if ( m_ortho && orthoFrom )
	{
		// orto: kurzor se pohybuje po vodorovné/svislé přímce od posledního bodu;
		// na ní se hledá průsečík s pomocnou čárou trasování nebo s nakreslenou čarou
		const CCVector2d Pc = applyOrtho( *orthoFrom, raw );
		CCVector2d dir = Pc - *orthoFrom;
		if ( dir.norm() < 1e-12 )
		{
			type = SnapType::None;
			return Pc;
		}
		dir.normalize();
		double best = tol;
		bool found = false;
		CCVector2d bestI;
		CCVector2d bestA;
		CCVector2d bestD;
		if ( m_trackingOn )
		{
			for ( const auto& r : trackRays( nullptr ) )
			{
				if ( std::abs( r.second.dot( dir ) ) > 0.995 )
				{
					continue; // rovnoběžná s orto
				}
				CCVector2d I;
				if ( lineIntersection( *orthoFrom, *orthoFrom + dir, r.first, r.first + r.second, I ) && dist( I, Pc ) < best )
				{
					best = dist( I, Pc );
					bestI = I;
					bestA = r.first;
					bestD = r.second;
					found = true;
				}
			}
		}
		if ( found )
		{
			type = SnapType::None;
			if ( lines )
			{
				lines->push_back( { bestA, bestD } );
				lines->push_back( { *orthoFrom, dir } );
			}
			return bestI;
		}
		CCVector2d I;
		if ( lineVsSegments( *orthoFrom, dir, Pc, I ) )
		{
			type = SnapType::Intersection;
			return I;
		}
		type = SnapType::None;
		return Pc;
	}

	if ( m_trackingOn )
	{
		// zdroje pomocných čar: získané body + poslední bod (vodorovně/svisle od něj)
		const TrackLines rays = trackRays( orthoFrom );
		CCVector2d T;
		TrackLines tl;
		if ( !rays.empty() && trackingPoint( raw, rays, T, &tl ) )
		{
			// pomocná čára × nakreslená čára
			CCVector2d I;
			if ( tl.size() == 1 && type == SnapType::OnLine && lineVsSegments( tl[0].first, tl[0].second, raw, I ) )
			{
				T = I;
				type = SnapType::Intersection;
			}
			else
			{
				type = SnapType::None;
			}
			if ( lines )
			{
				*lines = tl;
			}
			return T;
		}
	}
	return P;
}

DrawTool::TrackLines DrawTool::trackRays( const CCVector2d* from ) const
{
	// pomocné čáry: z každého získaného bodu ve směru os pohledu a v prodloužení čáry, na které bod leží;
	// přes poslední dva získané body (šikmo); od posledního bodu ve směru os
	TrackLines rays;
	const double ang = viewAngle();
	const CCVector2d d0( std::cos( ang ), std::sin( ang ) );
	const CCVector2d d1( -d0.y, d0.x );
	auto addRay = [&rays]( const CCVector2d& A, CCVector2d d )
	{
		if ( d.norm() < 1e-12 )
		{
			return;
		}
		d.normalize();
		for ( const auto& r : rays )
		{
			// stejná přímka už je
			if ( std::abs( r.second.x * d.y - r.second.y * d.x ) < 1e-6 && std::abs( ( A - r.first ).x * r.second.y - ( A - r.first ).y * r.second.x ) < 1e-6 )
			{
				return;
			}
		}
		rays.push_back( { A, d } );
	};
	for ( size_t i = 0; i < m_acquired.size(); ++i )
	{
		addRay( m_acquired[i], d0 );
		addRay( m_acquired[i], d1 );
		if ( i < m_acqDirs.size() )
		{
			for ( const CCVector2d& d : m_acqDirs[i] )
			{
				addRay( m_acquired[i], d );
			}
		}
	}
	if ( m_acquired.size() >= 2 )
	{
		const CCVector2d& A = m_acquired[m_acquired.size() - 2];
		const CCVector2d& B = m_acquired.back();
		addRay( A, B - A );
	}
	if ( from )
	{
		addRay( *from, d0 );
		addRay( *from, d1 );
	}
	return rays;
}

bool DrawTool::trackingPoint( const CCVector2d& raw, const TrackLines& rays, CCVector2d& out, TrackLines* lines ) const
{
	const double tol = SnapPixels * pixelSize();

	struct Hit
	{
		CCVector2d P;
		CCVector2d dir;
		double dist;
	};
	std::vector<Hit> hits;
	for ( const auto& r : rays )
	{
		const CCVector2d& A = r.first;
		const CCVector2d& d = r.second;
		const double t = ( raw - A ).dot( d );
		const CCVector2d proj = A + d * t;
		const double dd = ( raw - proj ).norm();
		if ( dd < tol )
		{
			hits.push_back( { A, d, dd } );
		}
	}
	if ( hits.empty() )
	{
		return false;
	}

	// dvě pomocné čáry → průsečík (má přednost)
	double bestI = tol * 1.5;
	bool foundI = false;
	for ( size_t i = 0; i < hits.size(); ++i )
	{
		for ( size_t j = i + 1; j < hits.size(); ++j )
		{
			CCVector2d I;
			if ( lineIntersection( hits[i].P, hits[i].P + hits[i].dir, hits[j].P, hits[j].P + hits[j].dir, I ) && ( I - raw ).norm() < bestI )
			{
				bestI = ( I - raw ).norm();
				out = I;
				foundI = true;
				if ( lines )
				{
					lines->clear();
					lines->push_back( { hits[i].P, hits[i].dir } );
					lines->push_back( { hits[j].P, hits[j].dir } );
				}
			}
		}
	}
	if ( foundI )
	{
		return true;
	}

	// jedna pomocná čára → průmět
	const Hit* best = &hits[0];
	for ( const Hit& h : hits )
	{
		if ( h.dist < best->dist )
		{
			best = &h;
		}
	}
	out = best->P + best->dir * ( raw - best->P ).dot( best->dir );
	if ( lines )
	{
		lines->push_back( { best->P, best->dir } );
	}
	return true;
}

bool DrawTool::onGuide( const CCVector2d& P, CCVector2d* dir ) const
{
	if ( m_frame.plan || !m_refSnap )
	{
		return false;
	}
	const double tol = 0.5 * pixelSize() + 1e-6 * m_scale;
	for ( const Segment& s : collectSegments() )
	{
		if ( s.guide && dist( closestOnSegment( s.a, s.b, P ), P ) < tol )
		{
			if ( dir )
			{
				CCVector2d d = s.b - s.a;
				if ( d.norm() > 1e-12 )
				{
					d.normalize();
				}
				*dir = d;
			}
			return true;
		}
	}
	return false;
}

void DrawTool::onHoverTimeout()
{
	if ( !m_trackingOn || !m_hoverValid || !m_hasCursor || ( m_lastCand - m_hoverCand ).norm() > 1e-9 )
	{
		return;
	}
	m_acqDirs.resize( m_acquired.size() );
	// získat / zrušit bod
	for ( size_t i = 0; i < m_acquired.size(); ++i )
	{
		if ( ( m_acquired[i] - m_hoverCand ).norm() < 1e-9 )
		{
			m_acquired.erase( m_acquired.begin() + static_cast<long>( i ) );
			m_acqDirs.erase( m_acqDirs.begin() + static_cast<long>( i ) );
			updateTip();
			redrawOverlay();
			return;
		}
	}
	// směry čar, které v bodě končí nebo mají střed (prodloužení čáry)
	std::vector<CCVector2d> dirs;
	for ( const Segment& sg : collectSegments() )
	{
		if ( sg.arc )
		{
			continue;
		}
		const CCVector2d mid = ( sg.a + sg.b ) * 0.5;
		const double tolP = 1e-6 * m_scale;
		if ( dist( sg.a, m_hoverCand ) < tolP || dist( sg.b, m_hoverCand ) < tolP || dist( mid, m_hoverCand ) < tolP )
		{
			CCVector2d d = sg.b - sg.a;
			if ( d.norm() > 1e-9 )
			{
				d.normalize();
				dirs.push_back( d );
			}
		}
	}
	CCVector2d gd;
	if ( onGuide( m_hoverCand, &gd ) )
	{
		dirs.push_back( gd ); // pomocná čára po vodicí čáře
	}
	m_acquired.push_back( m_hoverCand );
	m_acqDirs.push_back( dirs );
	if ( m_acquired.size() > 3 )
	{
		m_acquired.erase( m_acquired.begin() );
		m_acqDirs.erase( m_acqDirs.begin() );
	}
	updateTip();
	redrawOverlay();
}

// ---------------------------------------------------------------- úpravy

ccPolyline* DrawTool::addLine( const CCVector2d& a, const CCVector2d& b, int cat, bool hidden, UndoItem* undo )
{
	if ( dist( a, b ) < 1e-6 )
	{
		return nullptr;
	}
	return addPolyline( { a, b }, cat, hidden, false, undo );
}

bool DrawTool::isArc( const ccHObject* obj )
{
	return obj && obj->hasMetaData( Drawing::MetaArc ) && obj->getMetaData( Drawing::MetaArc ).toBool();
}

std::vector<CCVector2d> DrawTool::polyPoints( ccPolyline* poly ) const
{
	std::vector<CCVector2d> out;
	if ( !poly )
	{
		return out;
	}
	for ( unsigned k = 0; k < poly->size(); ++k )
	{
		out.push_back( m_frame.toUV( CCVector3d::fromArray( poly->getPoint( k )->u ) ) );
	}
	return out;
}

void DrawTool::setPolyPoints( ccPolyline* poly, const std::vector<CCVector2d>& pts, UndoItem* undo )
{
	auto* verts = poly ? dynamic_cast<ccPointCloud*>( poly->getAssociatedCloud() ) : nullptr;
	if ( !verts || verts->size() != pts.size() || !lineExists( poly ) )
	{
		return;
	}
	if ( undo )
	{
		Action act;
		act.kind = Action::Modify;
		act.id = poly->getUniqueID();
		act.pts = polyPoints( poly );
		undo->push_back( act );
	}
	for ( unsigned k = 0; k < verts->size(); ++k )
	{
		setVertex( verts, k, m_frame.to3D( pts[k] ).toFloat() );
	}
	poly->setMetaData( "qRezy.fx", m_frame.N.x * m_frame.back );
	poly->setMetaData( "qRezy.fy", m_frame.N.y * m_frame.back );
	poly->setMetaData( "qRezy.fz", m_frame.N.z * m_frame.back );
	verts->invalidateBoundingBox();
	poly->prepareDisplayForRefresh();
}

int DrawTool::extendAllTo( ccPolyline* target, int& skipped )
{
	skipped = 0;
	ArcP tArc;
	const bool tIsArc = arcOf( target, tArc );
	CCVector2d ta;
	CCVector2d tb;
	if ( !tIsArc && !lineEnds( target, ta, tb ) )
	{
		return 0;
	}
	auto distTo = [&]( const CCVector2d& P )
	{
		if ( tIsArc )
		{
			return std::abs( ( P - tArc.c ).norm() - tArc.r );
		}
		const CCVector2d d = tb - ta;
		const double L = d.norm();
		return L > 1e-12 ? std::abs( d.x * ( P.y - ta.y ) - d.y * ( P.x - ta.x ) ) / L : ( P - ta ).norm();
	};
	UndoItem u;
	int done = 0;
	const std::vector<ccPolyline*> sel = m_selSet;
	for ( ccPolyline* p : sel )
	{
		if ( p == target || !lineExists( p ) || isText( p ) || isSymbol( p ) || isArc( p ) )
		{
			if ( p != target )
				++skipped;
			continue;
		}
		std::vector<CCVector2d> pts = polyPoints( p );
		const size_t n = pts.size();
		if ( n < 2 || ( n > 2 && ( pts.front() - pts.back() ).norm() < 1e-9 ) )
		{
			++skipped; // uzavřená lomená čára (rámeček)
			continue;
		}
		// posune se konec bližší cílové čáře, po směru krajního úseku
		const size_t e = distTo( pts.front() ) <= distTo( pts.back() ) ? 0 : n - 1;
		const CCVector2d P = pts[e];
		const CCVector2d inner = ( e == 0 ) ? pts[1] : pts[n - 2];
		CCVector2d I;
		bool ok = false;
		if ( tIsArc )
		{
			double best = 1e300;
			for ( const CCVector2d& h : circleLineHits( tArc.c, tArc.r, inner, P ) )
			{
				const double dd = ( h - P ).norm();
				if ( dd < best )
				{
					best = dd;
					I = h;
					ok = true;
				}
			}
		}
		else
		{
			ok = lineIntersection( inner, P, ta, tb, I );
		}
		if ( !ok || paramOn( inner, P, I ) <= 1e-6 )
		{
			++skipped; // rovnoběžná / mine oblouk / úsek by se obrátil
			continue;
		}
		if ( ( I - P ).norm() < 1e-9 )
		{
			++done; // už leží na cílové čáře
			continue;
		}
		if ( n == 2 )
		{
			setLine( p, e == 0 ? I : pts[0], e == 0 ? pts[1] : I, &u );
		}
		else
		{
			pts[e] = I;
			setPolyPoints( p, pts, &u );
		}
		++done;
	}
	if ( !u.empty() )
	{
		pushUndo( std::move( u ) );
	}
	return done;
}

void DrawTool::translateItem( ccPolyline* poly, const CCVector2d& d, bool copy, UndoItem* undo )
{
	if ( !lineExists( poly ) )
	{
		return;
	}
	std::vector<CCVector2d> pts = polyPoints( poly );
	const CCVector2d dd = ( isKota( poly ) && !m_frame.plan ) ? CCVector2d( d.x, 0.0 ) : d; // kóta: výška se nemění, jen vodorovně
	for ( CCVector2d& P : pts )
	{
		P += dd;
	}
	if ( pts.empty() )
	{
		return;
	}
	if ( !copy )
	{
		if ( isArc( poly ) || pts.size() > 2 )
		{
			setPolyPoints( poly, pts, undo ); // oblouk i lomená čára (rámeček popisu, odkazová čára) – všechny vrcholy
		}
		else
		{
			setLine( poly, pts.front(), pts.back(), undo );
		}
		return;
	}
	if ( isDim( poly ) )
	{
		remakeDim( poly, dd, nullptr, 0.0, undo );
		return;
	}
	if ( isKota( poly ) )
	{
		addKota( pts.front(), poly->getMetaData( "qRezy.kotaSide" ).toInt(), poly->getMetaData( "qRezy.kotaFmt" ).toInt(), poly->getMetaData( "qRezy.kotaScale" ).toInt(), undo, poly );
		return;
	}
	if ( isText( poly ) )
	{
		if ( ccPolyline* n = addText( pts.front(), poly->getMetaData( "qRezy.text" ).toString(), undo ) )
		{
			for ( const char* key : { "qRezy.textLevel", "qRezy.textH", "qRezy.textAng", "qRezy.textHL" } )
			{
				if ( poly->hasMetaData( key ) )
				{
					n->setMetaData( key, poly->getMetaData( key ) );
				}
			}
			if ( poly->hasMetaData( "qRezy.hKind" ) )
			{
				copyHeightMeta( poly, n ); // kopie výšky překladu apod. (čára v řezu u nového textu)
			}
		}
		return;
	}
	int c0;
	bool h0;
	lineAttrs( poly, c0, h0 );
	if ( isArc( poly ) )
	{
		addPolyline( pts, c0, h0, true, undo );
	}
	else if ( pts.size() > 2 )
	{
		addPolyline( pts, c0, h0, false, undo ); // lomená čára celá (metadata místnosti se nekopírují – místnost se nezdvojí)
	}
	else
	{
		addLine( pts.front(), pts.back(), c0, h0, undo );
	}
}

bool DrawTool::rejectArc( ccPolyline* poly )
{
	if ( !isArc( poly ) )
	{
		return false;
	}
	m_flash = QStringLiteral( "Oblouk tímto nástrojem upravit nejde (roh, vložit / smazat vrchol) – rozdělit, prodloužit/zkrátit, oříznout, rovnoběžka a úprava konce fungují." );
	Q_EMIT statusChanged( m_flash );
	return true;
}

ccPolyline* DrawTool::addPolyline( const std::vector<CCVector2d>& pts, int cat, bool hidden, bool arc, UndoItem* undo )
{
	ccHObject* group = drawingGroup( true );
	if ( !group || pts.size() < 2 )
	{
		return nullptr;
	}

	auto* verts = new ccPointCloud( "vertices" );
	verts->reserve( static_cast<unsigned>( pts.size() ) );
	for ( const CCVector2d& P : pts )
	{
		verts->addPoint( m_frame.to3D( P ).toFloat() );
	}
	verts->setEnabled( false );
	verts->setGlobalShift( m_shift );
	verts->setGlobalScale( m_scale );

	auto* poly = new RezLine( verts );
	poly->addChild( verts );
	poly->addPointIndex( 0, static_cast<unsigned>( pts.size() ) );
	poly->setClosed( false );
	poly->setGlobalShift( m_shift );
	poly->setGlobalScale( m_scale );
	poly->setDashed( hidden );
	poly->setColor( toRgb( Drawing::displayColor( cat, hidden ) ) );
	poly->showColors( true );
	poly->setWidth( 2 );
	poly->setName( Drawing::categoryName( cat ) + ( arc ? QStringLiteral( " – oblouk" ) : QString() ) + ( hidden ? QStringLiteral( " (zakrytá)" ) : QString() ) );
	poly->setMetaData( Drawing::MetaCategory, cat );
	poly->setMetaData( Drawing::MetaHidden, hidden );
	poly->setMetaData( Drawing::MetaView, m_frame.viewId );
	if ( arc )
	{
		poly->setMetaData( Drawing::MetaArc, true );
	}
	// posun čáry k pozorovateli (pro zobrazení ve 3D na skutečném místě)
	poly->setMetaData( "qRezy.fx", m_frame.N.x * m_frame.back );
	poly->setMetaData( "qRezy.fy", m_frame.N.y * m_frame.back );
	poly->setMetaData( "qRezy.fz", m_frame.N.z * m_frame.back );

	group->addChild( poly );
	prepareNewLine( poly );
	m_app->addToDB( poly, false, false, false, false );
	if ( undo )
	{
		Action act;
		act.kind = Action::Add;
		act.id = poly->getUniqueID();
		undo->push_back( act );
	}
	return poly;
}

void DrawTool::setLine( ccPolyline* poly, const CCVector2d& a, const CCVector2d& b, UndoItem* undo )
{
	CCVector2d oa;
	CCVector2d ob;
	if ( !lineEnds( poly, oa, ob ) )
	{
		return;
	}
	auto* verts = dynamic_cast<ccPointCloud*>( poly->getAssociatedCloud() );
	if ( !verts || verts->size() < 2 )
	{
		return;
	}
	if ( undo )
	{
		Action act;
		act.kind = Action::Modify;
		act.id = poly->getUniqueID();
		act.a = oa;
		act.b = ob;
		undo->push_back( act );
	}
	setVertex( verts, 0, m_frame.to3D( a ).toFloat() );
	setVertex( verts, verts->size() - 1, m_frame.to3D( b ).toFloat() );
	poly->setMetaData( "qRezy.fx", m_frame.N.x * m_frame.back );
	poly->setMetaData( "qRezy.fy", m_frame.N.y * m_frame.back );
	poly->setMetaData( "qRezy.fz", m_frame.N.z * m_frame.back );
	verts->invalidateBoundingBox();
	poly->prepareDisplayForRefresh();
}

void DrawTool::removeLine( ccPolyline* poly, UndoItem* undo )
{
	if ( !lineExists( poly ) )
	{
		return;
	}
	if ( poly == m_sel )
	{
		select( nullptr );
	}
	if ( isSelected( poly ) )
	{
		restoreLook( poly );
		m_selSet.erase( std::remove( m_selSet.begin(), m_selSet.end(), poly ), m_selSet.end() );
	}
	m_app->removeFromDB( poly, false ); // necháme si objekt kvůli Zpět
	if ( undo )
	{
		Action act;
		act.kind = Action::Remove;
		act.id = poly->getUniqueID();
		act.poly = poly;
		undo->push_back( act );
	}
	else
	{
		delete poly;
	}
}

void DrawTool::pushUndo( UndoItem&& u )
{
	if ( !u.empty() )
	{
		m_undo.push_back( std::move( u ) );
		if ( m_undo.size() > 500 )
		{
			// nejstarší krok zpět zahodit; smazané prvky drží jen on → uvolnit (jinak únik paměti)
			for ( Action& a : m_undo.front() )
			{
				if ( a.kind == Action::Remove && a.poly && !lineExists( a.poly ) )
				{
					delete a.poly;
					a.poly = nullptr;
				}
			}
			m_undo.erase( m_undo.begin() );
		}
		Q_EMIT drawingChanged();
	}
}

void DrawTool::select( ccPolyline* poly )
{
	ccPolyline* prev = m_sel;
	m_sel = poly;
	if ( prev && prev != poly && lineExists( prev ) )
	{
		restoreLook( prev );
	}
	if ( m_sel )
	{
		m_sel->setColor( ccColor::Rgb( 255, 220, 0 ) );
		m_sel->setWidth( 4 );
	}
	redraw3D();
}

void DrawTool::undo()
{
	if ( m_undo.empty() )
	{
		return;
	}
	select( nullptr );
	setSelection( {} );
	UndoItem u = std::move( m_undo.back() );
	m_undo.pop_back();

	for ( auto it = u.rbegin(); it != u.rend(); ++it )
	{
		Action& a = *it;
		switch ( a.kind )
		{
		case Action::Add:
			if ( ccHObject* obj = m_app->dbRootObject()->find( a.id ) )
			{
				m_app->removeFromDB( obj, true );
			}
			break;
		case Action::Remove:
			if ( a.poly )
			{
				if ( ccHObject* group = drawingGroup( true ) )
				{
					group->addChild( a.poly );
					prepareNewLine( a.poly );
					m_app->addToDB( a.poly, false, false, false, false );
				}
				a.poly = nullptr;
			}
			break;
		case Action::Modify:
			if ( ccHObject* obj = m_app->dbRootObject()->find( a.id ) )
			{
				if ( obj->isA( CC_TYPES::POLY_LINE ) )
				{
					if ( !a.pts.empty() )
						setPolyPoints( static_cast<ccPolyline*>( obj ), a.pts, nullptr );
					else
						setLine( static_cast<ccPolyline*>( obj ), a.a, a.b, nullptr );
				}
			}
			break;
		case Action::Attr:
			if ( ccHObject* obj = m_app->dbRootObject()->find( a.id ) )
			{
				if ( obj->isA( CC_TYPES::POLY_LINE ) )
				{
					applyLook( static_cast<ccPolyline*>( obj ), a.cat, a.hidden );
				}
			}
			break;
		}
	}

	if ( m_mode == Mode::Line && !m_chain.empty() )
	{
		// zrušená úsečka rozkreslené čáry vrací i poslední bod
		m_chain.pop_back();
		if ( m_chain.size() < 1 )
		{
			m_chain.clear();
		}
	}
	Q_EMIT drawingChanged();
	redraw3D();
	updateTip();
	updateStatus();
}

// ---------------------------------------------------------------- oblouk

std::vector<CCVector2d> DrawTool::arcPoints( const CCVector2d& C, double r, double a0, double sweep ) const
{
	// krok podle odchylky tětivy od oblouku (~0,5 mm), sudý počet úseků → prostřední vrchol = střed oblouku
	const double tol = 0.0005 * m_scale;
	double stepAng = ( r > tol ) ? 2.0 * std::acos( std::max( -1.0, 1.0 - tol / r ) ) : 0.2;
	stepAng = std::max( 0.5 / RadToDeg, std::min( 5.0 / RadToDeg, stepAng ) );
	int n = static_cast<int>( std::ceil( std::abs( sweep ) / stepAng ) );
	n = std::max( 8, std::min( 720, n ) );
	if ( n % 2 )
	{
		++n;
	}
	std::vector<CCVector2d> pts;
	pts.reserve( static_cast<size_t>( n ) + 1 );
	for ( int i = 0; i <= n; ++i )
	{
		const double a = a0 + sweep * i / n;
		pts.push_back( C + CCVector2d( std::cos( a ), std::sin( a ) ) * r );
	}
	return pts;
}

bool DrawTool::arcPreview( std::vector<CCVector2d>& pts ) const
{
	if ( m_mode != Mode::Arc || m_arcPts.size() != 2 || !m_hasCursor )
	{
		return false;
	}
	const CCVector2d S = m_arcPts[0];
	const CCVector2d P1 = m_arcPts[1];
	const CCVector2d Q = m_cursor;
	CCVector2d C;
	double r = 0.0;
	double a0 = 0.0;
	double sweep = 0.0;
	switch ( m_arcMethod )
	{
	case 0: // začátek – střed oblouku – konec (oblouk prochází všemi třemi body)
		if ( !arcFrom3( S, P1, Q, C, r, a0, sweep ) )
		{
			return false;
		}
		break;
	case 1: // začátek – konec – střed oblouku (třetí bod leží na oblouku)
		if ( !arcFrom3( S, Q, P1, C, r, a0, sweep ) )
		{
			return false;
		}
		break;
	default: // začátek – střed kružnice – konec (směr podle pohybu myši)
	{
		C = P1;
		r = dist( S, C );
		a0 = std::atan2( S.y - C.y, S.x - C.x );
		sweep = m_arcSweep;
		break;
	}
	}
	if ( r < 1e-6 || std::abs( sweep ) < 1e-4 )
	{
		return false;
	}
	pts = arcPoints( C, r, a0, sweep );
	return true;
}

// ---------------------------------------------------------------- čára z mračna

bool DrawTool::detectCloudLine( const CCVector2d& click )
{
	m_clHas = false;
	m_clJoin = false;
	ccGenericPointCloud* cloud = nullptr;
	if ( m_app && m_app->dbRootObject() && m_cloudID )
	{
		cloud = ccHObjectCaster::ToGenericPointCloud( m_app->dbRootObject()->find( m_cloudID ) );
	}
	if ( !cloud )
	{
		m_flash = QStringLiteral( "Čára z mračna: není vybrané mračno" );
		return false;
	}
	const std::vector<std::array<double, 4>> planes = m_sliceProvider ? m_sliceProvider() : std::vector<std::array<double, 4>>();
	const double sc = m_scale;
	const double R = 0.30 * sc;          // okolí kliknutí
	const double tol = std::max( 0.003, m_clTol ) * sc;
	const double gap = std::max( 0.01, m_clGap ) * sc;
	const double reach = 40.0 * sc;      // max. délka hledání podél přímky

	// body řezu v rovině kreslení (jen v dosahu)
	std::vector<CCVector2d> nearPts;
	std::vector<CCVector2d> all;
	const unsigned n = cloud->size();
	nearPts.reserve( 4096 );
	all.reserve( 65536 );
	for ( unsigned i = 0; i < n; ++i )
	{
		const CCVector3* P = cloud->getPoint( i );
		bool in = true;
		for ( const auto& e : planes )
		{
			if ( e[0] * P->x + e[1] * P->y + e[2] * P->z + e[3] < 0.0 )
			{
				in = false;
				break;
			}
		}
		if ( !in )
		{
			continue;
		}
		const CCVector2d uv = m_frame.toUV( CCVector3d( P->x, P->y, P->z ) );
		const double d = dist( uv, click );
		if ( d > reach )
		{
			continue;
		}
		all.push_back( uv );
		if ( d <= R )
		{
			nearPts.push_back( uv );
		}
	}
	if ( nearPts.size() < 12 )
	{
		m_flash = QStringLiteral( "Čára z mračna: u kliknutí je málo bodů řezu (%1) – klikněte blíž k bodům" ).arg( nearPts.size() );
		return false;
	}

	// RANSAC: přímka s nejvíce body v toleranci (pevné „náhodné“ pořadí kvůli opakovatelnosti)
	unsigned seed = 12345u;
	auto rnd = [&seed]( size_t m ) { seed = seed * 1103515245u + 12345u; return static_cast<size_t>( ( seed >> 8 ) % m ); };
	size_t bestCount = 0;
	CCVector2d bestP;
	CCVector2d bestD;
	for ( int it = 0; it < 400; ++it )
	{
		const CCVector2d& A = nearPts[rnd( nearPts.size() )];
		const CCVector2d& B = nearPts[rnd( nearPts.size() )];
		CCVector2d d = B - A;
		if ( d.norm() < 0.05 * sc )
		{
			continue;
		}
		d.normalize();
		const CCVector2d nn( -d.y, d.x );
		size_t cnt = 0;
		for ( const CCVector2d& Q : nearPts )
		{
			if ( std::abs( ( Q - A ).dot( nn ) ) <= tol )
			{
				++cnt;
			}
		}
		// při shodě přednost přímce blíž ke kliknutí
		if ( cnt > bestCount || ( cnt == bestCount && cnt > 0 && std::abs( ( click - A ).dot( nn ) ) < std::abs( ( click - bestP ).dot( CCVector2d( -bestD.y, bestD.x ) ) ) ) )
		{
			bestCount = cnt;
			bestP = A;
			bestD = d;
		}
	}
	if ( bestCount < 10 )
	{
		m_flash = QStringLiteral( "Čára z mračna: body u kliknutí netvoří přímku" );
		return false;
	}

	// zpřesnění (nejmenší čtverce kolmo k přímce) přes body v pásu, růst podél přímky s max. mezerou
	CCVector2d P0 = bestP;
	CCVector2d D = bestD;
	double tMin = 0.0;
	double tMax = 0.0;
	for ( int pass = 0; pass < 3; ++pass )
	{
		const CCVector2d nn( -D.y, D.x );
		std::vector<std::pair<double, CCVector2d>> band;
		for ( const CCVector2d& Q : all )
		{
			if ( std::abs( ( Q - P0 ).dot( nn ) ) <= tol )
			{
				band.push_back( { ( Q - P0 ).dot( D ), Q } );
			}
		}
		if ( band.size() < 10 )
		{
			break;
		}
		std::sort( band.begin(), band.end(), []( const std::pair<double, CCVector2d>& x, const std::pair<double, CCVector2d>& y ) { return x.first < y.first; } );
		const double t0 = ( click - P0 ).dot( D );
		size_t k0 = std::lower_bound( band.begin(), band.end(), t0, []( const std::pair<double, CCVector2d>& x, double v ) { return x.first < v; } ) - band.begin();
		if ( k0 >= band.size() )
		{
			k0 = band.size() - 1;
		}
		size_t lo = k0;
		while ( lo > 0 && band[lo].first - band[lo - 1].first <= gap )
		{
			--lo;
		}
		size_t hi = k0;
		while ( hi + 1 < band.size() && band[hi + 1].first - band[hi].first <= gap )
		{
			++hi;
		}
		if ( hi - lo + 1 < 10 )
		{
			m_flash = QStringLiteral( "Čára z mračna: příliš krátký úsek" );
			return false;
		}
		// PCA přes vybraný úsek
		CCVector2d m( 0, 0 );
		for ( size_t k = lo; k <= hi; ++k )
		{
			m += band[k].second;
		}
		m /= static_cast<double>( hi - lo + 1 );
		double sxx = 0.0;
		double sxy = 0.0;
		double syy = 0.0;
		for ( size_t k = lo; k <= hi; ++k )
		{
			const CCVector2d q = band[k].second - m;
			sxx += q.x * q.x;
			sxy += q.x * q.y;
			syy += q.y * q.y;
		}
		const double ang = 0.5 * std::atan2( 2.0 * sxy, sxx - syy );
		CCVector2d Dn( std::cos( ang ), std::sin( ang ) );
		if ( Dn.dot( D ) < 0 )
		{
			Dn = Dn * -1.0;
		}
		P0 = m;
		D = Dn;
		tMin = 1e300;
		tMax = -1e300;
		for ( size_t k = lo; k <= hi; ++k )
		{
			const double t = ( band[k].second - P0 ).dot( D );
			tMin = std::min( tMin, t );
			tMax = std::max( tMax, t );
		}
	}
	if ( tMax - tMin < 0.05 * sc )
	{
		m_flash = QStringLiteral( "Čára z mračna: příliš krátký úsek" );
		return false;
	}

	// napojení v rohu na okolní čáry – na obou koncích, nejen na předchozí čáru (a srovnání do pravého úhlu)
	m_clJoins.clear();
	const double reachJ = std::max( 0.005, m_clReach ) * sc; // napojení konce na průsečík (pole „roh do“)
	const double reachSq = 0.6 * sc;                         // hledání kolmé čáry pro srovnání do 90°
	std::vector<Segment> others;
	for ( const Segment& sg : collectSegments() )
	{
		if ( !sg.ref && !sg.arc && sg.poly && !isText( sg.poly ) && sg.poly->size() == 2 && dist( sg.a, sg.b ) > 1e-9 )
		{
			others.push_back( sg );
		}
	}
	if ( m_clSquare )
	{
		// téměř kolmá čára (do 3°), která se s novou potká u konce → přesně kolmo (přednost předchozí čáře)
		const CCVector2d A = P0 + D * tMin;
		const CCVector2d B = P0 + D * tMax;
		const Segment* ref = nullptr;
		double refScore = 1e300;
		for ( const Segment& sg : others )
		{
			CCVector2d pd = sg.b - sg.a;
			pd.normalize();
			if ( std::abs( pd.dot( D ) ) >= std::sin( 3.0 / RadToDeg ) )
			{
				continue;
			}
			CCVector2d I;
			if ( !lineIntersection( A, B, sg.a, sg.b, I ) )
			{
				continue;
			}
			const double dNew = std::min( dist( I, A ), dist( I, B ) );
			const double dOld = std::min( dist( I, sg.a ), dist( I, sg.b ) );
			const double t = paramOn( sg.a, sg.b, I );
			if ( dNew > reachSq || ( dOld > reachSq && ( t < 0.0 || t > 1.0 ) ) )
			{
				continue;
			}
			const double score = dNew + ( sg.poly == m_clPrev ? -1e6 : 0.0 );
			if ( score < refScore )
			{
				refScore = score;
				ref = &sg;
			}
		}
		if ( ref )
		{
			CCVector2d pd = ref->b - ref->a;
			pd.normalize();
			const CCVector2d mid = P0 + D * ( 0.5 * ( tMin + tMax ) );
			const double half = 0.5 * ( tMax - tMin );
			CCVector2d Dq( -pd.y, pd.x );
			if ( Dq.dot( D ) < 0 )
			{
				Dq = Dq * -1.0;
			}
			D = Dq;
			P0 = mid;
			tMin = -half;
			tMax = half;
		}
	}
	const double tMid = 0.5 * ( tMin + tMax );
	const double epsJ = 0.01 * sc;
	// konec staré čáry je volný = nekončí na něm ani na něj nenavazuje jiná čára (roh už hotový → neprodlužovat)
	auto endFree = [&]( const Segment& sg, const CCVector2d& P )
	{
		for ( const Segment& o : others )
		{
			if ( o.poly != sg.poly && dist( closestOnSegment( o.a, o.b, P ), P ) < epsJ )
			{
				return false;
			}
		}
		return true;
	};
	// prodloužení P→Q nesmí přetnout jinou čáru (např. druhý líc zdi) – jinak by spojilo přes mezeru
	auto crosses = [&]( const CCVector2d& P, const CCVector2d& Q, const void* skip1, const void* skip2 )
	{
		if ( dist( P, Q ) < epsJ )
		{
			return false;
		}
		for ( const Segment& o : others )
		{
			if ( o.poly == skip1 || o.poly == skip2 )
			{
				continue;
			}
			CCVector2d X;
			if ( !lineIntersection( P, Q, o.a, o.b, X ) )
			{
				continue;
			}
			const double u = paramOn( P, Q, X );
			const double v = paramOn( o.a, o.b, X );
			const double mu = epsJ / dist( P, Q );
			const double mv = epsJ / dist( o.a, o.b );
			if ( u > mu && u < 1.0 - mu && v > -mv && v < 1.0 + mv )
			{
				return true;
			}
		}
		return false;
	};
	for ( int e = 0; e < 2; ++e )
	{
		const CCVector2d A = P0 + D * tMin;
		const CCVector2d B = P0 + D * tMax;
		const CCVector2d E = e == 0 ? A : B;
		const Segment* best = nullptr;
		double bestScore = 1e300;
		CCVector2d bestI;
		int bestEnd = -1; // -1 = T (stará čára se nemění)
		for ( const Segment& sg : others )
		{
			CCVector2d pd = sg.b - sg.a;
			const double Lo = pd.norm();
			pd = pd / Lo;
			if ( std::abs( pd.dot( D ) ) > std::cos( 20.0 / RadToDeg ) )
			{
				continue; // jen různoběžné čáry
			}
			CCVector2d I;
			if ( !lineIntersection( A, B, sg.a, sg.b, I ) )
			{
				continue;
			}
			const double ti = ( I - P0 ).dot( D );
			const double dE = dist( I, E );
			if ( dE > reachJ || ( e == 0 ? ti > tMid : ti < tMid ) )
			{
				continue;
			}
			const double dA = dist( I, sg.a );
			const double dB = dist( I, sg.b );
			const double t = paramOn( sg.a, sg.b, I );
			if ( crosses( E, I, sg.poly, nullptr ) )
			{
				continue; // mezi koncem nové čáry a průsečíkem leží jiná čára
			}
			double score;
			int end;
			const bool outside = t < 0.0 || t > 1.0;
			if ( std::min( dA, dB ) <= reachJ && outside )
			{
				// L: prodloužit starou čáru – jen volný konec a bez přetnutí jiné čáry
				const CCVector2d& Eo = dA <= dB ? sg.a : sg.b;
				if ( !endFree( sg, Eo ) || crosses( Eo, I, sg.poly, nullptr ) )
				{
					continue;
				}
				score = dE + std::min( dA, dB );
				end = dA <= dB ? 0 : 1;
			}
			else if ( std::min( dA, dB ) <= reachJ )
			{
				// průsečík na staré čáře u konce: zkrátit ji jen když je konec volný, jinak T (hotový roh nerozbít)
				score = dE + std::min( dA, dB );
				end = endFree( sg, dA <= dB ? sg.a : sg.b ) ? ( dA <= dB ? 0 : 1 ) : -1;
			}
			else if ( t > 0.0 && t < 1.0 )
			{
				score = dE + reachJ; // T – konec nové čáry k čáře
				end = -1;
			}
			else
			{
				continue;
			}
			if ( score < bestScore )
			{
				bestScore = score;
				best = &sg;
				bestI = I;
				bestEnd = end;
			}
		}
		if ( !best )
		{
			continue;
		}
		const double ti = ( bestI - P0 ).dot( D );
		if ( e == 0 )
			tMin = ti;
		else
			tMax = ti;
		if ( bestEnd >= 0 )
		{
			auto it = std::find_if( m_clJoins.begin(), m_clJoins.end(), [best]( const ClJoin& j ) { return j.poly == best->poly; } );
			if ( it == m_clJoins.end() )
			{
				m_clJoins.push_back( { best->poly, best->a, best->b } );
				it = m_clJoins.end() - 1;
			}
			( bestEnd == 0 ? it->a : it->b ) = bestI;
		}
		m_clJoin = true;
	}
	if ( tMax - tMin < 0.05 * sc )
	{
		m_flash = QStringLiteral( "Čára z mračna: příliš krátký úsek" );
		m_clJoins.clear();
		m_clJoin = false;
		return false;
	}
	m_clA = P0 + D * tMin;
	m_clB = P0 + D * tMax;
	m_clHas = true;
	return true;
}

void DrawTool::acceptCloudLine()
{
	if ( !m_clHas )
	{
		return;
	}
	UndoItem u;
	for ( const ClJoin& j : m_clJoins )
	{
		if ( lineExists( j.poly ) )
		{
			setLine( j.poly, j.a, j.b, &u );
		}
	}
	m_clJoins.clear();
	ccPolyline* p = addLine( m_clA, m_clB, m_category, m_hidden, &u );
	pushUndo( std::move( u ) );
	m_clPrev = p;
	m_clHas = false;
	m_clJoin = false;
}

void DrawTool::slicePoints2D( std::vector<CCVector2d>& out, const CCVector2d* center, double reach ) const
{
	out.clear();
	ccGenericPointCloud* cloud = nullptr;
	if ( m_app && m_app->dbRootObject() && m_cloudID )
	{
		cloud = ccHObjectCaster::ToGenericPointCloud( m_app->dbRootObject()->find( m_cloudID ) );
	}
	if ( !cloud )
	{
		return;
	}
	const std::vector<std::array<double, 4>> planes = m_sliceProvider ? m_sliceProvider() : std::vector<std::array<double, 4>>();
	const unsigned n = cloud->size();
	for ( unsigned i = 0; i < n; ++i )
	{
		const CCVector3* P = cloud->getPoint( i );
		bool in = true;
		for ( const auto& e : planes )
		{
			if ( e[0] * P->x + e[1] * P->y + e[2] * P->z + e[3] < 0.0 )
			{
				in = false;
				break;
			}
		}
		if ( !in )
		{
			continue;
		}
		const CCVector2d uv = m_frame.toUV( CCVector3d( P->x, P->y, P->z ) );
		if ( center && dist( uv, *center ) > reach )
		{
			continue;
		}
		out.push_back( uv );
	}
}

CloudLines::Params DrawTool::cloudParams() const
{
	CloudLines::Params p;
	p.scale = m_scale;
	p.tol = std::max( 0.003, m_clTol ) * m_scale;
	p.gap = std::max( 0.01, m_clGap ) * m_scale;
	p.minLen = std::max( 0.05, m_clMinLen ) * m_scale;
	p.square = m_clSquare;
	return p;
}

void DrawTool::detectRoom( const CCVector2d& click )
{
	m_clBatch.clear();
	m_clRoomClick = click;
	QApplication::setOverrideCursor( Qt::WaitCursor );
	std::vector<CCVector2d> pts;
	slicePoints2D( pts, &click, 25.0 * m_scale );
	double openRays = 1.0;
	double openFlood = 1.0;
	if ( pts.size() >= 20 )
	{
		// obě metody: paprsky z kliknutí (v1.15) a rozlití volné plochy; pravoúhlost do 5°,
		// shodné hrany = fáze 1, hrany jen jedné metody ležící na bodech = fáze 2
		const CloudLines::Params p = cloudParams();
		CloudLinesV15::Params p15;
		p15.tol = p.tol;
		p15.gap = p.gap;
		p15.minLen = p.minLen;
		p15.scale = p.scale;
		p15.square = p.square;
		std::vector<CloudLines::Seg> rays;
		for ( const CloudLinesV15::Seg& sg : CloudLinesV15::room( pts, click, p15, openRays ) )
		{
			CloudLines::Seg s;
			s.a = sg.a;
			s.b = sg.b;
			rays.push_back( s );
		}
		const std::vector<CloudLines::Seg> flood = CloudLines::room( pts, click, p, openFlood );
		m_clBatch = CloudLines::combineRoom( rays, flood, pts, p, ( p.square ? 5.0 : 90.0 ) / RadToDeg );
	}
	QApplication::restoreOverrideCursor();
	if ( m_clBatch.empty() )
	{
		m_flash = QStringLiteral( "Místnost: nenašel jsem obrys – klikněte dál od zdi, doprostřed místnosti" );
	}
	else
	{
		m_flash = roomPrompt();
		if ( openFlood > 0.99 && openRays > 0.25 )
		{
			m_flash += QStringLiteral( " – pozor, místnost není uzavřená" );
		}
	}
}

QString DrawTool::roomPrompt() const
{
	static const char* names[] = { "obě metody se shodují", "jen jedna metoda – zkontrolujte" };
	const int ph = std::max( 0, std::min( 1, batchPhase() ) );
	int n = 0;
	int n2 = 0;
	for ( const CloudLines::Seg& sg : m_clBatch )
	{
		n += sg.cls == ph ? 1 : 0;
		n2 += sg.cls > ph ? 1 : 0;
	}
	return QStringLiteral( "Místnost %1/2 (%2): %3 čar%4 – Enter nebo klik do místnosti = potvrdit, pravé = přeskočit, klik do jiné = další místnost" )
	    .arg( ph + 1 )
	    .arg( QString::fromUtf8( names[ph] ) )
	    .arg( n )
	    .arg( n2 > 0 ? QStringLiteral( " (pak ještě %1)" ).arg( n2 ) : QString() );
}

void DrawTool::detectBatch()
{
	m_clBatch.clear();
	QApplication::setOverrideCursor( Qt::WaitCursor );
	std::vector<CCVector2d> pts;
	slicePoints2D( pts, nullptr, 0.0 );
	const CloudLines::Params p = cloudParams();
	std::vector<CloudLines::Seg> segs = CloudLines::batch( pts, p );
	// vynechat úseky, které už jsou nakreslené (oba konce u rovnoběžné čáry)
	std::vector<Segment> drawn;
	for ( const Segment& sg : collectSegments() )
	{
		if ( !sg.ref && !sg.arc && sg.poly && !isText( sg.poly ) )
		{
			drawn.push_back( sg );
		}
	}
	const double nearTol = 2.0 * p.tol + 0.01 * m_scale;
	for ( const CloudLines::Seg& sg : segs )
	{
		bool dup = false;
		for ( const Segment& d : drawn )
		{
			if ( dist( closestOnSegment( d.a, d.b, sg.a ), sg.a ) < nearTol && dist( closestOnSegment( d.a, d.b, sg.b ), sg.b ) < nearTol )
			{
				dup = true;
				break;
			}
		}
		if ( !dup )
		{
			m_clBatch.push_back( sg );
		}
	}
	QApplication::restoreOverrideCursor();
	m_flash = m_clBatch.empty() ? QStringLiteral( "Hromadně: v plátku nejsou žádné nové přímé úseky" ) : batchPrompt();
}

int DrawTool::batchPhase() const
{
	int ph = 3;
	for ( const CloudLines::Seg& sg : m_clBatch )
	{
		ph = std::min( ph, sg.cls );
	}
	return ph;
}

QString DrawTool::batchPrompt() const
{
	static const char* names[] = { "jisté – uzavřené místnosti", "navazující čáry s volným koncem", "nejisté – zkontrolujte" };
	const int ph = std::max( 0, std::min( 2, batchPhase() ) );
	int n = 0;
	for ( const CloudLines::Seg& sg : m_clBatch )
	{
		n += sg.cls == ph ? 1 : 0;
	}
	return QStringLiteral( "Hromadně %1/3 (%2): %3 čar – Enter nebo klik = potvrdit, pravé = přeskočit, Esc = konec" )
	    .arg( ph + 1 )
	    .arg( QString::fromUtf8( names[ph] ) )
	    .arg( n );
}

void DrawTool::skipBatchPhase()
{
	const int ph = batchPhase();
	m_clBatch.erase( std::remove_if( m_clBatch.begin(), m_clBatch.end(), [ph]( const CloudLines::Seg& sg ) { return sg.cls == ph; } ), m_clBatch.end() );
	const bool room = m_mode == Mode::CloudRoom;
	m_flash = m_clBatch.empty() ? ( room ? QStringLiteral( "Místnost: hotovo" ) : QStringLiteral( "Hromadně: hotovo" ) ) : ( room ? roomPrompt() : batchPrompt() );
}

void DrawTool::acceptBatch()
{
	if ( m_clBatch.empty() )
	{
		return;
	}
	// po fázích podle jistoty: přidat jen aktuální fázi (místnost má vše ve fázi 0), zbytek nechat k dalšímu potvrzení
	const int ph = batchPhase();
	UndoItem u;
	int n = 0;
	for ( const CloudLines::Seg& sg : m_clBatch )
	{
		if ( sg.cls == ph && dist( sg.a, sg.b ) > 1e-9 )
		{
			addLine( sg.a, sg.b, m_category, m_hidden, &u );
			++n;
		}
	}
	pushUndo( std::move( u ) );
	m_clBatch.erase( std::remove_if( m_clBatch.begin(), m_clBatch.end(), [ph]( const CloudLines::Seg& sg ) { return sg.cls == ph; } ), m_clBatch.end() );
	m_flash = m_clBatch.empty() ? QStringLiteral( "Přidáno čar: %1" ).arg( n )
	                            : QStringLiteral( "Přidáno čar: %1. " ).arg( n ) + ( m_mode == Mode::CloudRoom ? roomPrompt() : batchPrompt() );
}

// ---------------------------------------------------------------- režimy

bool DrawTool::previewGeometry( CCVector2d& a, CCVector2d& b ) const
{
	if ( m_mode == Mode::SectionDef )
	{
		if ( m_step != 2 )
		{
			return false;
		}
		a = m_base;
		b = m_secB;
		return true;
	}
	CCVector2d sa;
	CCVector2d sb;
	if ( !m_hasCursor || !lineEnds( m_sel, sa, sb ) || isArc( m_sel ) ) // oblouky mají vlastní náhled
	{
		return false;
	}

	switch ( m_mode )
	{
	case Mode::Move:
	case Mode::Copy:
	{
		if ( m_step != 2 || isArc( m_sel ) )
		{
			return false;
		}
		const CCVector2d d = m_cursor - m_base;
		a = sa + d;
		b = sb + d;
		return true;
	}
	case Mode::Offset:
	{
		CCVector2d u = sb - sa;
		if ( u.norm() < 1e-9 )
		{
			return false;
		}
		u.normalize();
		const CCVector2d n( -u.y, u.x );
		const double side = ( m_cursor - sa ).dot( n );
		const double d = m_offsetDist > 0.0 ? m_offsetDist * m_scale : std::abs( side );
		const CCVector2d off = n * ( side >= 0 ? d : -d );
		a = sa + off;
		b = sb + off;
		return true;
	}
	case Mode::Break:
	{
		if ( m_step != 1 )
		{
			return false;
		}
		a = m_base;
		b = closestOnSegment( sa, sb, m_cursor );
		return true;
	}
	case Mode::Extend:
	{
		const CCVector2d fixed = ( m_selEnd == 0 ) ? sb : sa;
		const CCVector2d moving = ( m_selEnd == 0 ) ? sa : sb;
		CCVector2d u = moving - fixed;
		if ( u.norm() < 1e-9 )
		{
			return false;
		}
		u.normalize();
		const double L = ( m_cursor - fixed ).dot( u );
		if ( L <= 1e-6 )
		{
			return false;
		}
		const CCVector2d moved = fixed + u * L;
		a = ( m_selEnd == 0 ) ? moved : sa;
		b = ( m_selEnd == 0 ) ? sb : moved;
		return true;
	}
	default:
		return false;
	}
}

void DrawTool::onDataPoint( const QPoint& pos )
{
	SnapType st;
	switch ( m_mode )
	{
	case Mode::Line:
	{
		const CCVector2d P = cursorPoint( pos, st, m_chain.empty() ? nullptr : &m_chain.back() );
		if ( !m_chain.empty() )
		{
			UndoItem u;
			addLine( m_chain.back(), P, m_category, m_hidden, &u );
			pushUndo( std::move( u ) );
		}
		m_chain.push_back( P );
		m_perpLock = false; // kolmice platí jen pro jeden úsek
		break;
	}
	case Mode::Arc:
	{
		const CCVector2d P = cursorPoint( pos, st, m_arcPts.empty() ? nullptr : &m_arcPts.back() );
		if ( m_arcPts.size() < 2 )
		{
			if ( m_arcPts.empty() || dist( P, m_arcPts.back() ) > 1e-6 )
			{
				m_arcPts.push_back( P );
				if ( m_arcPts.size() == 2 && m_arcMethod == 2 )
				{
					// sledování směru oblouku pohybem myši od začátku
					m_arcSweep = 0.0;
					m_arcPrevAng = std::atan2( m_arcPts[0].y - P.y, m_arcPts[0].x - P.x );
				}
			}
		}
		else
		{
			m_cursor = P;
			std::vector<CCVector2d> pts;
			if ( arcPreview( pts ) )
			{
				UndoItem u;
				addPolyline( pts, m_category, m_hidden, true, &u );
				pushUndo( std::move( u ) );
			}
			m_arcPts.clear();
			m_arcSweep = 0.0;
		}
		break;
	}
	case Mode::CloudLine:
	{
		CCVector2d click;
		if ( !screenToLocal( pos, click ) )
		{
			break;
		}
		if ( m_clHas )
		{
			// klik na náhled = jen potvrdit; jinde = potvrdit a hledat další čáru
			const bool onPreview = dist( closestOnSegment( m_clA, m_clB, click ), click ) < 10.0 * pixelSize();
			acceptCloudLine();
			if ( onPreview )
			{
				break;
			}
		}
		detectCloudLine( click );
		break;
	}
	case Mode::CloudRoom:
	{
		CCVector2d click;
		if ( !screenToLocal( pos, click ) )
		{
			break;
		}
		if ( !m_clBatch.empty() )
		{
			// klik ve stejné místnosti = potvrdit aktuální fázi; jinde = potvrdit fázi, zbytek zahodit a další místnost
			const bool same = dist( click, m_clRoomClick ) < 0.5 * m_scale;
			acceptBatch();
			if ( same )
			{
				break;
			}
			m_clBatch.clear();
		}
		detectRoom( click );
		break;
	}
	case Mode::CloudBatch:
	{
		if ( !m_clBatch.empty() )
		{
			acceptBatch();
		}
		else
		{
			detectBatch();
		}
		break;
	}
	case Mode::Delete:
	{
		if ( ccPolyline* p = pickLine( pos ) )
		{
			UndoItem u;
			removeLine( p, &u );
			pushUndo( std::move( u ) );
		}
		break;
	}
	case Mode::RotateView:
	{
		// 2 body: směr 1. → 2. bod bude na obrazovce vodorovně doprava
		if ( m_step == 0 )
		{
			m_base = cursorPoint( pos, st, nullptr );
			m_step = 1;
		}
		else
		{
			const CCVector2d B = cursorPoint( pos, st, nullptr );
			if ( ( B - m_base ).norm() > 1e-6 )
			{
				const CCVector3d A3 = m_frame.to3D( m_base, false );
				const CCVector3d B3 = m_frame.to3D( B, false );
				Q_EMIT rotateViewRequested( std::atan2( B3.y - A3.y, B3.x - A3.x ) );
				const Mode back = m_prevMode;
				m_mode = back;
				Q_EMIT modeChanged( m_mode );
				resetTool();
				return;
			}
		}
		break;
	}
	case Mode::Measure:
	{
		const CCVector2d P = cursorPoint( pos, st, ( m_step == 1 ) ? &m_measA : nullptr );
		if ( m_step == 0 || m_measDone )
		{
			m_measA = P;
			m_measDone = false;
			m_step = 1;
		}
		else
		{
			m_measB = P;
			m_measDone = true;
			m_step = 0;
		}
		break;
	}
	case Mode::SectionDef:
	{
		if ( m_step == 0 )
		{
			m_base = cursorPoint( pos, st, nullptr );
			m_step = 1;
		}
		else if ( m_step == 1 )
		{
			m_secB = cursorPoint( pos, st, &m_base );
			if ( dist( m_secB, m_base ) > 1e-3 )
			{
				m_step = 2;
			}
		}
		else
		{
			CCVector2d C;
			if ( screenToLocal( pos, C ) )
			{
				const CCVector3d A3 = m_frame.to3D( m_base, false );
				const CCVector3d B3 = m_frame.to3D( m_secB, false );
				const CCVector3d C3 = m_frame.to3D( C, false );
				// (okno / dveře / popis místnosti čekají na výšku dál – nový pomocný řez jde udělat kdykoli, C)
				if ( m_defKind == 2 && m_frame.plan )
				{
					// pomocný řez: čára a šipky zůstanou v půdorysu, dokud je nezruší pravé tlačítko (v klidu nástroje)
					CCVector2d d = m_secB - m_base;
					d.normalize();
					CCVector2d n( -d.y, d.x );
					if ( ( C - m_base ).dot( n ) < 0 )
					{
						n = n * -1.0;
					}
					m_auxKeep = true;
					m_auxKA = A3;
					m_auxKB = B3;
					m_auxKN = m_frame.to3D( m_base + n, false ) - A3;
				}
				Q_EMIT sectionDefined( m_defKind, A3.x, A3.y, B3.x, B3.y, C3.x, C3.y );
				if ( m_secReturn != 0 )
				{
					finishSecReturn( true ); // popis místnosti / okno: výška z tohoto řezu
					return;
				}
			}
			m_mode = m_prevMode;
			Q_EMIT modeChanged( m_mode );
			resetTool();
			return;
		}
		break;
	}
	case Mode::RoomLabel:
	{
		const CCVector2d P = cursorPoint( pos, st, m_step > 0 ? &m_lead0 : nullptr );
		if ( m_roomPlacing )
		{
			if ( !m_roomLab.leader )
			{
				buildRoomLabel( P );
			}
			else if ( m_step == 0 )
			{
				m_lead0 = P; // kroužek v místnosti
				m_step = 1;
			}
			else if ( m_step == 1 )
			{
				m_lead1 = P; // lom odkazové čáry
				m_step = 2;
			}
			else
			{
				buildRoomLabel( P );
			}
			break;
		}
		// obrys místnosti po bodech: klik = bod, klik na první bod nebo Enter = uzavřít → výměra, pomocný řez na podlahu a strop
		if ( !m_frame.plan )
		{
			m_flash = QStringLiteral( "Popis místnosti jen v půdorysu" );
			break;
		}
		if ( m_roomPolyDone )
		{
			// nový obrys (předchozí místnost bez popisu)
			m_roomPoly.clear();
			m_roomPolyDone = false;
			m_doorPend = false;
		}
		const CCVector2d Q = cursorPoint( pos, st, m_roomPoly.empty() ? nullptr : &m_roomPoly.back() );
		if ( m_roomPoly.size() >= 3 )
		{
			CCVector2d raw;
			const bool rawOk = screenToLocal( pos, raw );
			if ( dist( Q, m_roomPoly.front() ) <= 1e-6 * m_scale || ( rawOk && dist( raw, m_roomPoly.front() ) <= PickPixels * pixelSize() ) )
			{
				finishRoomPoly();
				break;
			}
		}
		if ( m_roomPoly.empty() || dist( m_roomPoly.back(), Q ) > 1e-6 * m_scale )
		{
			m_roomPoly.push_back( Q );
		}
		m_step = static_cast<int>( m_roomPoly.size() );
		break;
	}
	case Mode::Door:
	case Mode::Opening:
	{
		// dveře: 1. klik závěs, 2. klik druhý konec otvoru, 3. klik strana otevírání; okno: 2 body otvoru, 3. klik strana kóty
		if ( m_step == 0 )
		{
			m_base = cursorPoint( pos, st, nullptr );
			m_step = 1;
		}
		else if ( m_step == 1 )
		{
			m_secB = cursorPoint( pos, st, &m_base );
			if ( dist( m_secB, m_base ) > 0.05 * m_scale )
			{
				m_step = 2;
			}
		}
		else
		{
			CCVector2d C;
			if ( screenToLocal( pos, C ) )
			{
				buildDoor( m_base, m_secB, C, m_mode == Mode::Opening );
			}
			m_step = 0;
		}
		break;
	}
	case Mode::Move:
	case Mode::Copy:
	{
		if ( m_step == 0 )
		{
			if ( ccPolyline* p = pickLine( pos ) )
			{
				select( p );
				m_step = 1;
			}
		}
		else if ( m_step == 1 )
		{
			m_base = cursorPoint( pos, st, nullptr );
			m_step = 2;
		}
		else if ( !m_selSet.empty() )
		{
			// přesun / kopie celého výběru
			m_cursor = cursorPoint( pos, st, &m_base );
			const CCVector2d d = m_cursor - m_base;
			UndoItem u;
			std::vector<ccPolyline*> created;
			for ( ccPolyline* p : m_selSet )
			{
				translateItem( p, d, m_mode == Mode::Copy, &u );
			}
			pushUndo( std::move( u ) );
			if ( m_mode == Mode::Move )
			{
				m_step = 1; // výběr zůstává, další přesun od nového výchozího bodu
			}
		}
		else
		{
			m_cursor = cursorPoint( pos, st, &m_base );
			if ( lineExists( m_sel ) )
			{
				UndoItem u;
				translateItem( m_sel, m_cursor - m_base, m_mode == Mode::Copy, &u );
				pushUndo( std::move( u ) );
				if ( m_mode == Mode::Move )
				{
					select( nullptr );
					m_step = 0;
				}
			}
		}
		break;
	}
	case Mode::Select:
	case Mode::Modify:
	{
		// úprava prvku / úchop: 1. klik vybere konec, 2. klik ho položí
		if ( m_step == 0 )
		{
			if ( m_mode == Mode::Select )
			{
				break; // výběr obsluhuje eventFilter
			}
			CCVector2d click;
			ccPolyline* p = pickLine( pos, &click );
			if ( p )
			{
				CCVector2d a;
				CCVector2d b;
				if ( !dimEnds( p, a, b ) )
				{
					lineEnds( p, a, b );
				}
				m_selEnd = ( dist( click, a ) <= dist( click, b ) ) ? 0 : 1;
				m_fixed = ( m_selEnd == 0 ) ? b : a;
				select( p );
				m_step = 1;
			}
		}
		else
		{
			const CCVector2d P = cursorPoint( pos, st, &m_fixed );
			CCVector2d a;
			CCVector2d b;
			if ( lineEnds( m_sel, a, b ) )
			{
				UndoItem u;
				if ( isDim( m_sel ) )
				{
					ccPolyline* old = m_sel;
					select( nullptr );
					ccPolyline* nd = moveDimEnd( old, m_selEnd, P, &u ); // druhý konec i kótovací čára zůstávají, hodnota se přepočítá
					if ( m_mode == Mode::Select )
					{
						setSelection( nd ? std::vector<ccPolyline*>{ nd } : std::vector<ccPolyline*>{} );
					}
				}
				else if ( isText( m_sel ) )
				{
					setLine( m_sel, P, P, &u );
				}
				else if ( isArc( m_sel ) )
				{
					// oblouk: konec po kružnici ke kurzoru
					m_cursor = P;
					ArcP g;
					if ( arcEditGeom( g ) )
					{
						ccPolyline* old = m_sel;
						select( nullptr );
						ccPolyline* na = addArcLike( old, g.c, g.r, g.a0, g.sw, &u );
						if ( na )
						{
							removeLine( old, &u );
						}
						if ( m_mode == Mode::Select )
						{
							setSelection( na ? std::vector<ccPolyline*>{ na } : std::vector<ccPolyline*>{} );
						}
					}
				}
				else
				{
					setLine( m_sel, m_selEnd == 0 ? P : a, m_selEnd == 0 ? b : P, &u );
				}
				pushUndo( std::move( u ) );
			}
			select( nullptr );
			m_step = 0;
		}
		break;
	}
	case Mode::InsertVertex:
	{
		if ( m_step == 0 )
		{
			CCVector2d click;
			if ( ccPolyline* p = pickLine( pos, &click ) )
			{
				CCVector2d a;
				CCVector2d b;
				if ( !isText( p ) && !rejectArc( p ) && lineEnds( p, a, b ) && dist( a, b ) > 1e-9 )
				{
					select( p );
					m_fixed = a;
					m_far2 = b;
					m_step = 1;
				}
			}
		}
		else
		{
			const CCVector2d P = cursorPoint( pos, st, nullptr );
			if ( lineExists( m_sel ) && dist( P, m_fixed ) > 1e-9 && dist( P, m_far2 ) > 1e-9 )
			{
				int c0;
				bool h0;
				lineAttrs( m_sel, c0, h0 );
				ccPolyline* line = m_sel;
				select( nullptr );
				UndoItem u;
				setLine( line, m_fixed, P, &u );
				addLine( P, m_far2, c0, h0, &u );
				pushUndo( std::move( u ) );
			}
			select( nullptr );
			m_step = 0;
		}
		break;
	}
	case Mode::DeleteVertex:
	{
		// spoj dvou čar u kliknutí → jedna čára
		CCVector2d P;
		if ( !screenToLocal( pos, P ) )
		{
			break;
		}
		const double tol = SnapPixels * pixelSize();
		struct EndRef
		{
			ccPolyline* poly;
			CCVector2d at;
			CCVector2d other;
		};
		std::vector<EndRef> ends;
		for ( const Segment& sg : collectSegments() )
		{
			if ( sg.ref || sg.arc || isText( sg.poly ) )
			{
				continue;
			}
			if ( dist( sg.a, P ) < tol )
				ends.push_back( { sg.poly, sg.a, sg.b } );
			else if ( dist( sg.b, P ) < tol )
				ends.push_back( { sg.poly, sg.b, sg.a } );
		}
		if ( ends.empty() )
		{
			break;
		}
		// nejbližší vrchol a čáry, které v něm končí
		std::sort( ends.begin(), ends.end(), [&P]( const EndRef& x, const EndRef& y ) { return dist( x.at, P ) < dist( y.at, P ); } );
		const CCVector2d V = ends.front().at;
		std::vector<EndRef> atV;
		for ( const EndRef& e : ends )
		{
			if ( dist( e.at, V ) < 1e-3 * m_scale )
			{
				atV.push_back( e );
			}
		}
		if ( atV.size() != 2 )
		{
			Q_EMIT statusChanged( QStringLiteral( "Smazat vrchol: ve vrcholu se musí potkat právě dvě čáry (je jich %1)" ).arg( atV.size() ) );
			return;
		}
		UndoItem u;
		setLine( atV[0].poly, atV[0].other, atV[1].other, &u );
		removeLine( atV[1].poly, &u );
		pushUndo( std::move( u ) );
		break;
	}
	case Mode::BreakLine:
	{
		const CCVector2d P = cursorPoint( pos, st, m_step == 1 ? &m_base : nullptr );
		if ( m_step == 0 )
		{
			m_base = P;
			m_step = 1;
		}
		else if ( dist( P, m_base ) > 1e-9 )
		{
			const auto hits = breakLineHits( m_base, P );
			UndoItem u;
			for ( const auto& h : hits )
			{
				CCVector2d a;
				CCVector2d b;
				if ( !lineEnds( h.first, a, b ) )
				{
					continue;
				}
				const int cat = h.first->getMetaData( Drawing::MetaCategory ).toInt();
				const bool hid = h.first->getMetaData( Drawing::MetaHidden ).toBool();
				setLine( h.first, a, h.second, &u );
				addLine( h.second, b, cat, hid, &u );
			}
			// oblouky protnuté řeznou čarou
			int arcsCut = 0;
			{
				ccHObject* group = drawingGroup( false );
				std::vector<ccPolyline*> arcs;
				for ( unsigned i = 0; group && i < group->getChildrenNumber(); ++i )
				{
					ccHObject* ch = group->getChild( i );
					const int view = ch->hasMetaData( Drawing::MetaView ) ? ch->getMetaData( Drawing::MetaView ).toInt() : 0;
					if ( ch->isA( CC_TYPES::POLY_LINE ) && view == m_frame.viewId && isArc( ch ) && ch->isEnabled() )
						arcs.push_back( static_cast<ccPolyline*>( ch ) );
				}
				for ( ccPolyline* arc : arcs )
				{
					ArcP g;
					if ( !arcOf( arc, g ) )
						continue;
					const double total = std::abs( g.sw );
					const double sgn = g.sw >= 0 ? 1.0 : -1.0;
					const double minAng = 2.0 * pixelSize() / std::max( g.r, 1e-12 );
					std::vector<double> ts;
					for ( const CCVector2d& I : circleLineHits( g.c, g.r, m_base, P ) )
					{
						const double uu = paramOn( m_base, P, I );
						const double t = arcFwd( g, I );
						if ( uu >= 0.0 && uu <= 1.0 && t > minAng && t < total - minAng )
							ts.push_back( t );
					}
					if ( ts.empty() )
						continue;
					std::sort( ts.begin(), ts.end() );
					double prev = 0.0;
					for ( double t : ts )
					{
						addArcLike( arc, g.c, g.r, g.a0 + sgn * prev, sgn * ( t - prev ), &u );
						prev = t;
					}
					addArcLike( arc, g.c, g.r, g.a0 + sgn * prev, sgn * ( total - prev ), &u );
					removeLine( arc, &u );
					++arcsCut;
				}
				if ( !u.empty() )
				{
					pushUndo( std::move( u ) );
				}
			}
			m_flash = QStringLiteral( "Rozděleno čar: %1" ).arg( hits.size() + arcsCut );
			m_step = 0;
		}
		break;
	}
	case Mode::RefCopy:
	{
		const CCVector2d P = cursorPoint( pos, st, nullptr );
		if ( m_frame.plan )
		{
			m_flash = QStringLiteral( "Převzít z reference jde jen v řezu nebo pohledu" );
			break;
		}
		if ( m_step == 0 )
		{
			m_refCopyA = P;
			m_step = 1;
		}
		else
		{
			copyFromReference( m_refCopyA, P );
			m_step = 0;
		}
		break;
	}
	case Mode::Info:
	{
		ccPolyline* p = pickLine( pos );
		if ( !p )
		{
			m_flash = QStringLiteral( "Informace: klikněte na prvek" );
			break;
		}
		select( p );
		redraw2D();
		showInfo( p );
		break;
	}
	case Mode::Pin:
	{
		CCVector2d P = cursorPoint( pos, st, nullptr );
		const CCVector3d P3 = m_frame.to3D( P, false );
		Q_EMIT show3DRequested( P3.x, P3.y, m_frame.plan ? std::numeric_limits<double>::quiet_NaN() : P3.z );
		break;
	}
	case Mode::Kota:
	{
		if ( m_frame.plan )
		{
			m_flash = QStringLiteral( "Kóta jde jen v řezu nebo pohledu" );
			break;
		}
		if ( m_step == 0 )
		{
			m_kotaTip = cursorPoint( pos, st, nullptr );
			m_step = 1;
		}
		else
		{
			const CCVector2d P = cursorPoint( pos, st, nullptr );
			UndoItem u;
			// 2. klik = umístění kóty, jen vodorovně (výška zůstává z 1. kliku)
			addKota( CCVector2d( P.x, m_kotaTip.y ), P.x < m_kotaTip.x ? -1 : 1, m_kotaFmt, m_kotaScale, &u );
			pushUndo( std::move( u ) );
			m_step = 0;
		}
		break;
	}
	case Mode::Dim:
	{
		// délková kóta: 1. bod, 2. bod, poloha kótovací čáry; další body = řetěz na stejné čáře
		if ( m_dimWaitText )
		{
			// ruční text: klik = střed textu podél kótovací čáry, teprve teď se kóta vytvoří
			CCVector2d P;
			if ( screenToLocal( pos, P ) )
			{
				const CCVector2d perp( -m_dimDir.y, m_dimDir.x );
				const CCVector2d A1 = m_dimPrevA + perp * ( m_dimL - m_dimPrevA ).dot( perp );
				UndoItem u;
				addDimUV( m_dimPrevA, m_dimPrevB, m_dimL, m_dimDir, ( P - A1 ).dot( m_dimDir ), &u );
				pushUndo( std::move( u ) );
				refreshLayer();
			}
			m_dimWaitText = false;
			break;
		}
		const CCVector2d P = cursorPoint( pos, st, ( m_step == 1 || m_step == 3 ) ? &m_dimA : nullptr );
		if ( m_step == 0 )
		{
			m_dimA = P;
			m_step = 1;
		}
		else if ( m_step == 1 )
		{
			if ( ( P - m_dimA ).norm() < 1e-6 * m_scale )
			{
				break;
			}
			m_dimB = P;
			m_dimDir = dimDirFor( m_dimA, m_dimB );
			m_step = 2;
		}
		else
		{
			if ( m_step == 2 )
			{
				m_dimL = P; // poloha kótovací čáry
			}
			else
			{
				m_dimB = P; // řetěz: další bod
				if ( std::abs( ( m_dimB - m_dimA ).dot( m_dimDir ) ) < 1e-6 * m_scale )
				{
					break;
				}
			}
			m_dimPrevA = m_dimA;
			m_dimPrevB = m_dimB;
			if ( m_dimTextManual )
			{
				m_dimWaitText = true; // kóta vznikne až po umístění textu
			}
			else
			{
				UndoItem u;
				addDimUV( m_dimA, m_dimB, m_dimL, m_dimDir, std::numeric_limits<double>::quiet_NaN(), &u );
				pushUndo( std::move( u ) );
				refreshLayer();
			}
			m_dimChain = true;
			m_dimA = m_dimB;
			m_step = 3;
		}
		break;
	}
	case Mode::Text:
	{
		const CCVector2d P = cursorPoint( pos, st, nullptr );
		bool ok = false;
		const QString txt = QInputDialog::getText( qobject_cast<QWidget*>( m_winObject ), QStringLiteral( "Vložit text" ), QStringLiteral( "Text:" ), QLineEdit::Normal, m_lastText, &ok );
		if ( ok && !txt.trimmed().isEmpty() )
		{
			m_lastText = txt;
			UndoItem u;
			addText( P, txt, &u );
			pushUndo( std::move( u ) );
		}
		keepCrossCursor();
		break;
	}
	case Mode::Rotate:
	{
		if ( m_step == 0 )
		{
			if ( ccPolyline* p = pickLine( pos ) )
			{
				select( p );
				m_step = 1;
			}
		}
		else if ( m_step == 1 )
		{
			m_base = cursorPoint( pos, st, nullptr ); // střed otáčení
			m_step = 2;
		}
		else if ( m_step == 2 )
		{
			m_rotRef = cursorPoint( pos, st, &m_base ); // výchozí směr
			if ( dist( m_rotRef, m_base ) > 1e-9 )
			{
				m_step = 3;
			}
		}
		else
		{
			m_cursor = cursorPoint( pos, st, &m_base ); // cílový směr
			const double ang = rotAngle();
			const std::vector<ccPolyline*> targets = rotTargets();
			UndoItem u;
			for ( ccPolyline* p : targets )
			{
				rotateItem( p, m_base, ang, &u );
			}
			pushUndo( std::move( u ) );
			if ( !m_selSet.empty() )
			{
				pruneSelection();
				m_step = m_selSet.empty() ? 0 : 1;
			}
			else
			{
				select( nullptr );
				m_step = 0;
			}
		}
		break;
	}
	case Mode::PlaceText:
	{
		const CCVector2d P = cursorPoint( pos, st, nullptr );
		if ( m_placeNorth )
		{
			buildNorth( P, false, nullptr );
			m_placeNorth = false;
			m_placeText.clear();
			const Mode back = ( m_prevMode == Mode::PlaceText ) ? Mode::Select : m_prevMode;
			QTimer::singleShot( 0, this, [this, back]() { setMode( back ); } );
			break;
		}
		if ( m_placeBeam && !m_placeText.isEmpty() )
		{
			if ( m_step == 0 )
			{
				m_beamA = P; // začátek odkazové čáry
				m_step = 1;
				break;
			}
			buildBeam( P );
			m_placeText.clear();
			m_placeBeam = false;
			m_step = 0;
			const Mode back = ( m_prevMode == Mode::PlaceText ) ? Mode::Select : m_prevMode;
			QTimer::singleShot( 0, this, [this, back]() { setMode( back ); } );
			break;
		}
		if ( !m_placeText.isEmpty() )
		{
			if ( ccPolyline* tx = addTextAt( placeOrigin( P ), m_placeText, m_placeAng, m_placeLevel ) )
			{
				// výšky z pomocného řezu (překlad → krátká čára v řezu u textu)
				for ( auto it = m_placeMeta.cbegin(); it != m_placeMeta.cend(); ++it )
				{
					tx->setMetaData( it.key(), it.value() );
				}
			}
			m_placeMeta.clear();
			m_placeText.clear();
		}
		const Mode back = ( m_prevMode == Mode::PlaceText ) ? Mode::Select : m_prevMode;
		QTimer::singleShot( 0, this, [this, back]() { setMode( back ); } );
		break;
	}
	case Mode::EditText:
	{
		ccPolyline* p = pickLine( pos );
		if ( p && p->getMetaData( "qRezy.roomLabelId" ).toInt() > 0 )
		{
			// popis místnosti: upravit celý popis (číslo, podlaha, výška, výměra, název) – i uložené výšky pro řezy
			const int id = p->getMetaData( "qRezy.roomLabelId" ).toInt();
			for ( ccPolyline* q : roomLabelParts( id ) )
			{
				if ( q->hasMetaData( "qRezy.roomCursor" ) )
				{
					RoomLabelData d;
					d.number = q->getMetaData( "qRezy.roomLabNo" ).toString();
					d.floor = q->getMetaData( "qRezy.roomLabFloor" ).toString();
					d.height = q->getMetaData( "qRezy.roomLabHeight" ).toString();
					d.area = q->getMetaData( "qRezy.roomLabArea" ).toString();
					d.name = q->getMetaData( "qRezy.roomLabName" ).toString();
					d.floorLocal = q->getMetaData( "qRezy.roomLabFloorLocal" ).toBool();
					d.leader = q->hasMetaData( "qRezy.roomLead0" );
					d.floorBpv = q->hasMetaData( "qRezy.roomFloor" ) ? q->getMetaData( "qRezy.roomFloor" ).toDouble() : std::numeric_limits<double>::quiet_NaN();
					QTimer::singleShot( 0, this, [this, id, d]() { Q_EMIT roomLabelEditRequested( id, d ); } );
					break;
				}
			}
			break;
		}
		if ( !p || !isText( p ) || isSymbol( p ) )
		{
			m_flash = QStringLiteral( "Klikněte na text" );
			break;
		}
		select( p );
		redraw2D();
		bool ok = false;
		const QString old = p->getMetaData( "qRezy.text" ).toString();
		const QString txt = QInputDialog::getText( qobject_cast<QWidget*>( m_winObject ), QStringLiteral( "Upravit text" ), QStringLiteral( "Text:" ), QLineEdit::Normal, old, &ok );
		select( nullptr );
		if ( ok && !txt.trimmed().isEmpty() && txt != old )
		{
			const CCVector2d P = m_frame.toUV( CCVector3d::fromArray( p->getPoint( 0 )->u ) );
			UndoItem u;
			ccPolyline* n = addText( P, txt, &u );
			if ( n )
			{
				for ( const char* key : { "qRezy.textLevel", "qRezy.textH", "qRezy.imported", "qRezy.textAng", "qRezy.textHL" } )
				{
					if ( p->hasMetaData( key ) )
					{
						n->setMetaData( key, p->getMetaData( key ) );
					}
				}
				// výšky (okno, dveře, překlad, …) přepočítat podle nového čísla
				copyHeightMeta( p, n );
				if ( !updateHeightMeta( n, txt ) )
				{
					m_flash = QStringLiteral( "Text nejde přečíst jako výška – uložená výška pro řez zůstala původní" );
				}
			}
			removeLine( p, &u );
			pushUndo( std::move( u ) );
		}
		keepCrossCursor();
		break;
	}
	case Mode::Offset:
	{
		if ( m_step == 0 )
		{
			ccPolyline* p = pickLine( pos );
			if ( p && !isText( p ) )
			{
				select( p );
				m_step = 1;
			}
		}
		else
		{
			m_cursor = cursorPoint( pos, st, nullptr );
			CCVector2d a;
			CCVector2d b;
			ArcP g;
			if ( arcOf( m_sel, g ) )
			{
				// oblouk: soustředný oblouk, vzdálenost zadaná nebo ke kurzoru, strana podle kurzoru
				const double dc = ( m_cursor - g.c ).norm();
				const double d = m_offsetDist > 0.0 ? m_offsetDist * m_scale : std::abs( dc - g.r );
				const double r2 = dc >= g.r ? g.r + d : g.r - d;
				if ( r2 > 1e-6 * m_scale && d > 1e-9 )
				{
					UndoItem u;
					addPolyline( arcPoints( g.c, r2, g.a0, g.sw ), m_category, m_hidden, true, &u ); // rovnoběžka: hladina a zakrytí z panelu
					pushUndo( std::move( u ) );
				}
			}
			else if ( previewGeometry( a, b ) )
			{
				UndoItem u;
				addLine( a, b, m_category, m_hidden, &u ); // rovnoběžka: hladina a zakrytí z panelu (ne ze zdrojové čáry)
				pushUndo( std::move( u ) );
			}
		}
		break;
	}
	case Mode::Extend:
	{
		if ( m_step == 0 )
		{
			CCVector2d click;
			ccPolyline* p = pickLine( pos, &click );
			if ( p && !isText( p ) )
			{
				CCVector2d a;
				CCVector2d b;
				lineEnds( p, a, b );
				m_selEnd = ( dist( click, a ) < dist( click, b ) ) ? 0 : 1;
				select( p );
				m_step = 1;
			}
		}
		else
		{
			m_cursor = cursorPoint( pos, st, nullptr );
			CCVector2d a;
			CCVector2d b;
			ArcP g;
			if ( isArc( m_sel ) )
			{
				// oblouk: konec po kružnici ke kurzoru (prodloužit i zkrátit)
				if ( arcEditGeom( g ) )
				{
					UndoItem u;
					ccPolyline* old = m_sel;
					select( nullptr );
					if ( addArcLike( old, g.c, g.r, g.a0, g.sw, &u ) )
					{
						removeLine( old, &u );
					}
					pushUndo( std::move( u ) );
				}
			}
			else if ( previewGeometry( a, b ) )
			{
				UndoItem u;
				setLine( m_sel, a, b, &u );
				pushUndo( std::move( u ) );
			}
			select( nullptr );
			m_step = 0;
		}
		break;
	}
	case Mode::Corner:
	{
		CCVector2d click;
		ccPolyline* p = pickLine( pos, &click );
		if ( !p || rejectArc( p ) )
		{
			return;
		}
		if ( m_step == 0 )
		{
			select( p );
			m_selClick = click;
			m_step = 1;
		}
		else if ( p != m_sel )
		{
			CCVector2d a1;
			CCVector2d b1;
			CCVector2d a2;
			CCVector2d b2;
			CCVector2d I;
			if ( lineEnds( m_sel, a1, b1 ) && lineEnds( p, a2, b2 ) && lineIntersection( a1, b1, a2, b2, I ) )
			{
				// zachová se ta část čáry, na kterou se kliklo
				auto fix = [&]( const CCVector2d& a, const CCVector2d& b, const CCVector2d& c, CCVector2d& na, CCVector2d& nb )
				{
					const double ti = paramOn( a, b, I );
					const double tc = paramOn( a, b, c );
					if ( tc < ti )
					{
						na = a;
						nb = I;
					}
					else
					{
						na = I;
						nb = b;
					}
				};
				CCVector2d n1a;
				CCVector2d n1b;
				CCVector2d n2a;
				CCVector2d n2b;
				fix( a1, b1, m_selClick, n1a, n1b );
				fix( a2, b2, click, n2a, n2b );
				ccPolyline* first = m_sel;
				select( nullptr );
				UndoItem u;
				setLine( first, n1a, n1b, &u );
				setLine( p, n2a, n2b, &u );
				pushUndo( std::move( u ) );
			}
			else
			{
				select( nullptr );
			}
			m_step = 0;
		}
		break;
	}
	case Mode::Break:
	{
		// rozdělit: 2 body na čáře → část mezi nimi se smaže; dvakrát stejný bod = jen rozdělit
		if ( m_step == 0 )
		{
			ccPolyline* p = pickLine( pos );
			ArcP g;
			if ( p && arcOf( p, g ) )
			{
				// oblouk: bod na kružnici
				const CCVector2d Q = cursorPoint( pos, st, nullptr );
				const CCVector2d d = Q - g.c;
				select( p );
				m_base = d.norm() > 1e-12 ? g.c + d * ( g.r / d.norm() ) : Q;
				m_step = 1;
			}
			else if ( p && !isText( p ) )
			{
				CCVector2d a;
				CCVector2d b;
				lineEnds( p, a, b );
				select( p );
				m_base = closestOnSegment( a, b, cursorPoint( pos, st, nullptr ) );
				m_step = 1;
			}
		}
		else if ( isArc( m_sel ) )
		{
			// oblouk: 2 body → část mezi nimi se smaže; stejný bod = jen rozdělit
			ArcP g;
			if ( arcOf( m_sel, g ) )
			{
				const CCVector2d P2 = cursorPoint( pos, st, nullptr );
				const double total = std::abs( g.sw );
				const double sgn = g.sw >= 0 ? 1.0 : -1.0;
				double t1 = std::min( arcFwd( g, m_base ), total );
				double t2 = std::min( arcFwd( g, P2 ), total );
				const double minAng = 2.0 * pixelSize() / std::max( g.r, 1e-12 );
				ccPolyline* arc = m_sel;
				select( nullptr );
				UndoItem u;
				if ( std::abs( t2 - t1 ) < minAng )
				{
					if ( t1 > minAng && total - t1 > minAng )
					{
						addArcLike( arc, g.c, g.r, g.a0, sgn * t1, &u );
						addArcLike( arc, g.c, g.r, g.a0 + sgn * t1, sgn * ( total - t1 ), &u );
						removeLine( arc, &u );
					}
				}
				else
				{
					if ( t1 > t2 )
						std::swap( t1, t2 );
					if ( t1 > minAng )
						addArcLike( arc, g.c, g.r, g.a0, sgn * t1, &u );
					if ( total - t2 > minAng )
						addArcLike( arc, g.c, g.r, g.a0 + sgn * t2, sgn * ( total - t2 ), &u );
					removeLine( arc, &u );
				}
				if ( !u.empty() )
				{
					pushUndo( std::move( u ) );
				}
			}
			select( nullptr );
			m_step = 0;
		}
		else
		{
			CCVector2d a;
			CCVector2d b;
			if ( lineEnds( m_sel, a, b ) )
			{
				const CCVector2d P2 = closestOnSegment( a, b, cursorPoint( pos, st, nullptr ) );
				const int cat = m_sel->getMetaData( Drawing::MetaCategory ).toInt();
				const bool hid = m_sel->getMetaData( Drawing::MetaHidden ).toBool();
				const double minLen = 2.0 * pixelSize();
				ccPolyline* line = m_sel;
				select( nullptr );
				UndoItem u;
				if ( dist( P2, m_base ) < minLen )
				{
					if ( dist( m_base, a ) > minLen && dist( m_base, b ) > minLen )
					{
						setLine( line, a, m_base, &u );
						addLine( m_base, b, cat, hid, &u );
					}
				}
				else
				{
					double t1 = paramOn( a, b, m_base );
					double t2 = paramOn( a, b, P2 );
					if ( t1 > t2 )
					{
						std::swap( t1, t2 );
					}
					const CCVector2d C1 = a + ( b - a ) * t1;
					const CCVector2d C2 = a + ( b - a ) * t2;
					const bool keep1 = dist( a, C1 ) > minLen;
					const bool keep2 = dist( C2, b ) > minLen;
					if ( keep1 )
					{
						setLine( line, a, C1, &u );
						if ( keep2 )
						{
							addLine( C2, b, cat, hid, &u );
						}
					}
					else if ( keep2 )
					{
						setLine( line, C2, b, &u );
					}
					else
					{
						removeLine( line, &u );
					}
				}
				if ( !u.empty() )
				{
					pushUndo( std::move( u ) );
				}
			}
			select( nullptr );
			m_step = 0;
		}
		break;
	}
	case Mode::ExtendTo:
	{
		if ( m_step == 1 )
		{
			ccPolyline* t = pickLine( pos );
			if ( !t || isText( t ) || isSymbol( t ) )
			{
				m_flash = QStringLiteral( "Prodloužit k čáře: klikněte na cílovou čáru" );
				break;
			}
			int skipped = 0;
			const int n = extendAllTo( t, skipped );
			setSelection( {} );
			m_step = 0;
			m_flash = skipped > 0 ? QStringLiteral( "Prodloužit k čáře: upraveno %1, přeskočeno %2 (rovnoběžné, oblouky, uzavřené nebo by se čára obrátila)" ).arg( n ).arg( skipped )
			                      : QStringLiteral( "Prodloužit k čáře: upraveno %1 čar" ).arg( n );
		}
		break;
	}
	case Mode::Trim:
	{
		// oříznout/prodloužit k prvku: 1. čára = hranice, pak libovolně čar k oříznutí
		CCVector2d click;
		ccPolyline* p = pickLine( pos, &click );
		if ( !p || isText( p ) )
		{
			return;
		}
		ArcP bArc;
		ArcP tArc;
		if ( m_step == 0 )
		{
			select( p );
			m_step = 1;
		}
		else if ( p != m_sel && ( arcOf( p, tArc ) || arcOf( m_sel, bArc ) ) )
		{
			// oblouk jako hranice nebo jako ořezávaný prvek
			const bool tIsArc = arcOf( p, tArc );
			const bool bIsArc = arcOf( m_sel, bArc );
			CCVector2d ba;
			CCVector2d bb;
			if ( !bIsArc && !lineEnds( m_sel, ba, bb ) )
			{
				return;
			}
			UndoItem u;
			if ( tIsArc )
			{
				const std::vector<CCVector2d> hits = bIsArc ? circleCircleHits( tArc.c, tArc.r, bArc.c, bArc.r ) : circleLineHits( tArc.c, tArc.r, ba, bb );
				const double total = std::abs( tArc.sw );
				const double sgn = tArc.sw >= 0 ? 1.0 : -1.0;
				const double eps = 1e-6;
				const double tc = std::min( arcFwd( tArc, click ), total );
				double bestIn = -1.0;
				double bestExt = 1e9;
				bool extEnd = true;
				double extF = 0.0;
				for ( const CCVector2d& I : hits )
				{
					const double f = arcFwd( tArc, I );
					if ( f > eps && f < total - eps )
					{
						if ( bestIn < 0 || std::abs( f - tc ) < std::abs( bestIn - tc ) )
							bestIn = f;
					}
					else
					{
						const double eEnd = f >= total ? f - total : 1e9;
						const double eStart = TwoPi - f;
						if ( eEnd < bestExt )
						{
							bestExt = eEnd;
							extEnd = true;
							extF = f;
						}
						if ( eStart < bestExt )
						{
							bestExt = eStart;
							extEnd = false;
							extF = f;
						}
					}
				}
				ccPolyline* na = nullptr;
				if ( bestIn >= 0 )
				{
					// zůstane část, na kterou se kliklo
					if ( tc < bestIn )
						na = addArcLike( p, tArc.c, tArc.r, tArc.a0, sgn * bestIn, &u );
					else
						na = addArcLike( p, tArc.c, tArc.r, tArc.a0 + sgn * bestIn, sgn * ( total - bestIn ), &u );
				}
				else if ( bestExt < 1e8 )
				{
					if ( extEnd )
						na = addArcLike( p, tArc.c, tArc.r, tArc.a0, sgn * extF, &u );
					else
						na = addArcLike( p, tArc.c, tArc.r, tArc.a0 - sgn * ( TwoPi - extF ), sgn * ( total + TwoPi - extF ), &u );
				}
				if ( na )
				{
					removeLine( p, &u );
				}
			}
			else
			{
				// čára k oblouku (kružnici)
				CCVector2d a;
				CCVector2d b;
				if ( lineEnds( p, a, b ) )
				{
					const double tc = paramOn( a, b, click );
					bool found = false;
					double bestT = 0.0;
					double bestScore = 1e18;
					for ( const CCVector2d& I : circleLineHits( bArc.c, bArc.r, a, b ) )
					{
						const double ti = paramOn( a, b, I );
						const double score = ( ti > 0.0 && ti < 1.0 ) ? std::abs( ti - tc ) : 1e6 + std::min( std::abs( ti - 1.0 ), std::abs( ti ) );
						if ( score < bestScore )
						{
							bestScore = score;
							bestT = ti;
							found = true;
						}
					}
					if ( found )
					{
						const CCVector2d I = a + ( b - a ) * bestT;
						CCVector2d na = a;
						CCVector2d nb = b;
						if ( bestT > 0.0 && bestT < 1.0 )
						{
							if ( tc < bestT )
								nb = I;
							else
								na = I;
						}
						else if ( bestT >= 1.0 )
						{
							nb = I;
						}
						else
						{
							na = I;
						}
						if ( dist( na, nb ) > 1e-9 )
						{
							setLine( p, na, nb, &u );
						}
					}
				}
			}
			if ( !u.empty() )
			{
				pushUndo( std::move( u ) );
			}
		}
		else if ( p != m_sel )
		{
			CCVector2d ba;
			CCVector2d bb;
			CCVector2d a;
			CCVector2d b;
			CCVector2d I;
			if ( lineEnds( m_sel, ba, bb ) && lineEnds( p, a, b ) && lineIntersection( a, b, ba, bb, I ) )
			{
				const double ti = paramOn( a, b, I );
				const double tc = paramOn( a, b, click );
				CCVector2d na = a;
				CCVector2d nb = b;
				if ( ti > 0.0 && ti < 1.0 )
				{
					// hranice čáru protíná → zůstane část, na kterou se kliklo
					if ( tc < ti )
						nb = I;
					else
						na = I;
				}
				else if ( ti >= 1.0 )
				{
					nb = I; // prodloužit konec b
				}
				else
				{
					na = I; // prodloužit konec a
				}
				if ( dist( na, nb ) > 1e-9 )
				{
					UndoItem u;
					setLine( p, na, nb, &u );
					pushUndo( std::move( u ) );
				}
			}
		}
		break;
	}
	}

	m_typed.clear();
	redraw3D();
	updateTip();
	updateStatus();
}

void DrawTool::onTypedValue( double v )
{
	if ( v <= 0.0 )
	{
		return;
	}
	const double L = v * m_scale;

	if ( ( m_mode == Mode::Modify || m_mode == Mode::Select ) && m_step == 1 && m_hasCursor && lineExists( m_sel ) && !isText( m_sel ) && !isArc( m_sel ) )
	{
		// nová délka čáry od pevného konce ve směru kurzoru
		CCVector2d dir = m_cursor - m_fixed;
		if ( dir.norm() < 1e-9 )
		{
			return;
		}
		dir.normalize();
		const CCVector2d P = m_fixed + dir * L;
		CCVector2d a;
		CCVector2d b;
		lineEnds( m_sel, a, b );
		UndoItem u;
		setLine( m_sel, m_selEnd == 0 ? P : a, m_selEnd == 0 ? b : P, &u );
		pushUndo( std::move( u ) );
		select( nullptr );
		m_step = 0;
		return;
	}
	switch ( m_mode )
	{
	case Mode::Line:
	{
		if ( !m_hasCursor )
		{
			return;
		}
		if ( m_cursorTracked )
		{
			// vzdálenost od získaného bodu po pomocné čáře
			CCVector2d dir = m_cursor - m_trackFrom;
			if ( dir.norm() < 1e-9 )
			{
				return;
			}
			dir.normalize();
			const CCVector2d P = m_trackFrom + dir * L;
			if ( !m_chain.empty() )
			{
				UndoItem u;
				addLine( m_chain.back(), P, m_category, m_hidden, &u );
				pushUndo( std::move( u ) );
			}
			m_chain.push_back( P );
			m_acquired.clear();
	m_acqDirs.clear();
			break;
		}
		if ( m_chain.empty() )
		{
			return;
		}
		const CCVector2d target = m_ortho ? applyOrtho( m_chain.back(), m_cursor ) : m_cursor;
		CCVector2d dir = target - m_chain.back();
		if ( m_perpLock )
		{
			dir = m_perpDir * ( ( m_cursor - m_chain.back() ).dot( m_perpDir ) >= 0 ? 1.0 : -1.0 );
		}
		if ( dir.norm() < 1e-9 )
		{
			return;
		}
		dir.normalize();
		const CCVector2d P = m_chain.back() + dir * L;
		UndoItem u;
		addLine( m_chain.back(), P, m_category, m_hidden, &u );
		pushUndo( std::move( u ) );
		m_chain.push_back( P );
		m_perpLock = false;
		break;
	}
	case Mode::Move:
	case Mode::Copy:
	{
		if ( m_step != 2 || !m_hasCursor )
		{
			return;
		}
		CCVector2d dir = m_cursor - m_base;
		if ( dir.norm() < 1e-9 )
		{
			return;
		}
		dir.normalize();
		const CCVector2d d = dir * L;
		UndoItem u;
		if ( !m_selSet.empty() )
		{
			for ( ccPolyline* p : m_selSet )
			{
				translateItem( p, d, m_mode == Mode::Copy, &u );
			}
			if ( m_mode == Mode::Move )
			{
				m_step = 1;
			}
		}
		else if ( lineExists( m_sel ) )
		{
			translateItem( m_sel, d, m_mode == Mode::Copy, &u );
			if ( m_mode == Mode::Move )
			{
				select( nullptr );
				m_step = 0;
			}
		}
		pushUndo( std::move( u ) );
		break;
	}
	case Mode::Offset:
	{
		if ( m_step != 1 )
		{
			return;
		}
		const double savedDist = m_offsetDist;
		m_offsetDist = v;
		CCVector2d a;
		CCVector2d b;
		ArcP g;
		if ( m_hasCursor && arcOf( m_sel, g ) )
		{
			// oblouk: soustředný ve vzdálenosti v na stranu kurzoru
			const double r2 = ( m_cursor - g.c ).norm() >= g.r ? g.r + L : g.r - L;
			if ( r2 > 1e-6 * m_scale )
			{
				UndoItem u;
				addPolyline( arcPoints( g.c, r2, g.a0, g.sw ), m_category, m_hidden, true, &u ); // rovnoběžka: hladina a zakrytí z panelu
				pushUndo( std::move( u ) );
			}
		}
		else if ( previewGeometry( a, b ) )
		{
			UndoItem u;
			addLine( a, b, m_category, m_hidden, &u ); // rovnoběžka: hladina a zakrytí z panelu
			pushUndo( std::move( u ) );
		}
		m_offsetDist = savedDist;
		break;
	}
	case Mode::Extend:
	{
		// zadaná hodnota = nová celková délka čáry (u oblouku délka po oblouku, pevný druhý konec)
		CCVector2d sa;
		CCVector2d sb;
		if ( m_step != 1 || !lineEnds( m_sel, sa, sb ) )
		{
			return;
		}
		ArcP g;
		if ( arcOf( m_sel, g ) )
		{
			const double m = L / g.r;
			if ( m <= 1e-9 || m >= TwoPi )
			{
				return;
			}
			const double sgn = g.sw >= 0 ? 1.0 : -1.0;
			const double a0 = m_selEnd == 1 ? g.a0 : g.a0 + g.sw - sgn * m;
			UndoItem und;
			ccPolyline* old = m_sel;
			select( nullptr );
			if ( addArcLike( old, g.c, g.r, a0, sgn * m, &und ) )
			{
				removeLine( old, &und );
			}
			pushUndo( std::move( und ) );
			m_step = 0;
			break;
		}
		const CCVector2d fixed = ( m_selEnd == 0 ) ? sb : sa;
		const CCVector2d moving = ( m_selEnd == 0 ) ? sa : sb;
		CCVector2d u = moving - fixed;
		if ( u.norm() < 1e-9 )
		{
			return;
		}
		u.normalize();
		const CCVector2d moved = fixed + u * L;
		UndoItem und;
		setLine( m_sel, m_selEnd == 0 ? moved : sa, m_selEnd == 0 ? sb : moved, &und );
		pushUndo( std::move( und ) );
		select( nullptr );
		m_step = 0;
		break;
	}
	default:
		return;
	}
	redraw3D();
}

// ---------------------------------------------------------------- zobrazení

void DrawTool::clearOverlayPool()
{
	for ( ccPolyline* p : m_overlayPool )
	{
		if ( m_win )
		{
			m_win->removeFromOwnDB( p );
		}
		delete p;
	}
	m_overlayPool.clear();
}

void DrawTool::setOverlays( const std::vector<Overlay>& ovs )
{
	if ( !m_win )
	{
		return;
	}
	static const unsigned Capacity = 64;
	while ( m_overlayPool.size() < ovs.size() )
	{
		ccPointCloud* verts = nullptr;
		ccPolyline* p = make2DPolyline( verts, Capacity, ccColor::Rgb( 255, 255, 255 ), 1 );
		p->setDisplay( m_win );
		m_win->addToOwnDB( p );
		m_overlayPool.push_back( p );
	}
	for ( size_t i = 0; i < m_overlayPool.size(); ++i )
	{
		ccPolyline* p = m_overlayPool[i];
		if ( i >= ovs.size() || ovs[i].pts.size() < 2 )
		{
			p->setEnabled( false );
			continue;
		}
		const Overlay& o = ovs[i];
		auto* verts = static_cast<ccPointCloud*>( p->getAssociatedCloud() );
		const unsigned n = static_cast<unsigned>( std::min<size_t>( o.pts.size(), Capacity ) );
		for ( unsigned k = 0; k < n; ++k )
		{
			setVertex( verts, k, v3( o.pts[k], 0 ) );
		}
		p->clear();
		p->addPointIndex( 0, n );
		p->setColor( o.color );
		p->setWidth( o.width );
		p->setEnabled( true );
	}
}

void DrawTool::addMarker( std::vector<Overlay>& ovs, const CCVector2d& P, SnapType t, const ccColor::Rgb& col ) const
{
	CCVector2d C;
	if ( !localToScreen( P, C ) )
	{
		return;
	}
	const double r = 6.0;
	Overlay o;
	o.color = col;
	o.width = 2.0f;
	const double x = C.x;
	const double y = C.y;
	switch ( t )
	{
	case SnapType::Mid: // trojúhelník
		o.pts = { { x - r, y - r }, { x + r, y - r }, { x, y + r }, { x - r, y - r } };
		break;
	case SnapType::Intersection: // křížek
		o.pts = { { x - r, y - r }, { x + r, y + r }, { x, y }, { x - r, y + r }, { x + r, y - r } };
		break;
	case SnapType::OnLine: // kosočtverec
		o.pts = { { x, y - r }, { x + r, y }, { x, y + r }, { x - r, y }, { x, y - r } };
		break;
	case SnapType::None: // malé plus = získaný bod trasování
		o.pts = { { x - r, y }, { x + r, y } };
		ovs.push_back( o );
		o.pts = { { x, y - r }, { x, y + r } };
		break;
	default: // čtverec = konec
		o.pts = { { x - r, y - r }, { x + r, y - r }, { x + r, y + r }, { x - r, y + r }, { x - r, y - r } };
		break;
	}
	ovs.push_back( o );
}

void DrawTool::addArrow( std::vector<Overlay>& ovs, const CCVector2d& from, const CCVector2d& dir, double lenPx, const ccColor::Rgb& col ) const
{
	CCVector2d A;
	CCVector2d B;
	CCVector2d d = dir;
	if ( d.norm() < 1e-12 || !localToScreen( from, A ) || !localToScreen( from + d, B ) )
	{
		return;
	}
	// směr v pixelech
	CCVector2d u = B - A;
	if ( u.norm() < 1e-9 )
	{
		return;
	}
	u.normalize();
	const CCVector2d T = A + u * lenPx;
	const CCVector2d n( -u.y, u.x );
	const double h = 10.0;
	Overlay o;
	o.color = col;
	o.width = 2.0f;
	o.pts = { A, T };
	ovs.push_back( o );
	o.pts = { T - u * h + n * ( h * 0.5 ), T, T - u * h - n * ( h * 0.5 ) };
	ovs.push_back( o );
}

void DrawTool::updateTip()
{
	PerfScope perf_( "updateTip" );
	if ( !m_win )
	{
		return;
	}
	std::vector<Overlay> ovs;
	const ccColor::Rgb white( 255, 255, 255 );
	const ccColor::Rgb yellow( 255, 220, 0 );
	const ccColor::Rgb cyan( 0, 230, 230 );
	const ccColor::Rgb track( 120, 255, 120 );

	KotaGeom dimPrev;        // náhled délkové kóty (text se přidá k popiskům)
	bool dimPrevOn = false;
	bool dimLabelOn = false; // popisek délky jako u Měřit (pevná velikost na obrazovce)
	CCVector2d dimLabelP;
	double dimLabelLen = 0.0;
	auto segment = [&]( const CCVector2d& a, const CCVector2d& b, const ccColor::Rgb& col, float w )
	{
		CCVector2d A;
		CCVector2d B;
		if ( localToScreen( a, A ) && localToScreen( b, B ) )
		{
			Overlay o;
			o.pts = { A, B };
			o.color = col;
			o.width = w;
			ovs.push_back( o );
		}
	};

	// pomocné čáry trasování (přes celé okno) a získané body
	if ( m_trackingOn )
	{
		const double farLen = 2000.0 * pixelSize();
		for ( const auto& tl : m_trackLines )
		{
			// čárkovaně: řada krátkých úseků
			const double step = 12.0 * pixelSize();
			for ( double t = -farLen; t < farLen; t += 2 * step )
			{
				segment( tl.first + tl.second * t, tl.first + tl.second * ( t + step ), track, 1.0f );
			}
		}
		for ( const CCVector2d& A : m_acquired )
		{
			addMarker( ovs, A, SnapType::None, track );
		}
	}
	// kolmice: uchopený bod a jeho pata na kolmici
	if ( m_perpRefValid && m_hasCursor && m_mode == Mode::Line && m_perpLock )
	{
		addMarker( ovs, m_perpRef, m_perpRefType, ccColor::Rgb( 255, 220, 0 ) );
		segment( m_perpRef, m_cursor, ccColor::Rgb( 255, 220, 0 ), 1.0f );
	}

	if ( m_hasCursor )
	{
		// gumová úsečka od posledního bodu ke kurzoru
		const CCVector2d* from = nullptr;
		ccColor::Rgb col = white;
		if ( m_mode == Mode::Line && !m_chain.empty() )
		{
			from = &m_chain.back();
			col = toRgb( Drawing::displayColor( m_category, m_hidden ) );
		}
		else if ( ( ( m_mode == Mode::Move || m_mode == Mode::Copy ) && m_step == 2 ) || ( ( m_mode == Mode::SectionDef || m_mode == Mode::RotateView ) && m_step == 1 ) )
		{
			from = &m_base;
			if ( m_mode == Mode::SectionDef )
				col = cyan;
		}
		else if ( m_mode == Mode::Measure && m_step == 1 && !m_measDone )
		{
			from = &m_measA;
			col = yellow;
		}
		if ( from )
		{
			segment( *from, m_cursor, col, m_mode == Mode::Line ? 1.0f : 2.0f );
		}
		// úprava prvku / úchop: čára od pevného konce ke kurzoru (u délkové kóty náhled kóty s novou délkou)
		if ( ( m_mode == Mode::Modify || m_mode == Mode::Select ) && m_step == 1 )
		{
			CCVector2d da;
			CCVector2d db;
			if ( isDim( m_sel ) && m_hasCursor && dimEnds( m_sel, da, db ) )
			{
				auto uv = [this]( const CCVector3d& w ) { return CCVector2d( w.dot( m_frame.U ), w.dot( m_frame.V ) ); };
				const CCVector2d L = da + uv( CCVector3d( m_sel->getMetaData( "qRezy.dlx" ).toDouble(), m_sel->getMetaData( "qRezy.dly" ).toDouble(), m_sel->getMetaData( "qRezy.dlz" ).toDouble() ) );
				CCVector2d D = uv( CCVector3d( m_sel->getMetaData( "qRezy.ddx" ).toDouble(), m_sel->getMetaData( "qRezy.ddy" ).toDouble(), m_sel->getMetaData( "qRezy.ddz" ).toDouble() ) );
				const CCVector2d ab = db - da;
				const bool aligned = D.norm() > 1e-12 && ab.norm() > 1e-9 && std::abs( ab.x * D.y - ab.y * D.x ) / ( ab.norm() * D.norm() ) < 1e-6;
				const CCVector2d na = m_selEnd == 0 ? m_cursor : da;
				const CCVector2d nb = m_selEnd == 0 ? db : m_cursor;
				if ( aligned && ( nb - na ).norm() > 1e-9 )
				{
					D = ( nb - na ) / ( nb - na ).norm();
				}
				if ( D.norm() > 1e-12 )
				{
					D.normalize();
					auto v = [this]( const CCVector2d& w ) { return m_frame.U * w.x + m_frame.V * w.y; };
					const CCVector3d A3 = m_frame.to3D( na, false );
					const KotaGeom g = dimGeom( A3, A3 + v( nb - na ), A3 + v( L - na ), v( D ), m_frame.U, m_frame.V, std::numeric_limits<double>::quiet_NaN(), std::max( 1, m_sel->getMetaData( "qRezy.dimRound" ).toInt() ) );
					for ( size_t k = 0; k + 1 < g.segs.size(); k += 2 )
					{
						segment( m_frame.toUV( g.segs[k] ), m_frame.toUV( g.segs[k + 1] ), yellow, 1.5f );
					}
					dimLabelOn = true;
					dimLabelLen = std::abs( ( nb - na ).dot( D ) );
					dimLabelP = ( na + nb ) * 0.5;
				}
			}
			else if ( !isArc( m_sel ) )
			{
				segment( m_fixed, m_cursor, yellow, 2.0f );
			}
		}
		// oblouk: náhled nového oblouku (Upravit prvek, úchop, Prodloužit/zkrátit) a soustředného (Rovnoběžka)
		if ( ( ( m_mode == Mode::Modify || m_mode == Mode::Select || m_mode == Mode::Extend ) && m_step == 1 ) || ( m_mode == Mode::Offset && m_step == 1 ) )
		{
			ArcP g;
			bool ok = false;
			if ( m_mode == Mode::Offset )
			{
				if ( m_hasCursor && arcOf( m_sel, g ) )
				{
					const double dc = ( m_cursor - g.c ).norm();
					const double d = m_offsetDist > 0.0 ? m_offsetDist * m_scale : std::abs( dc - g.r );
					g.r = dc >= g.r ? g.r + d : g.r - d;
					ok = g.r > 1e-6 * m_scale;
				}
			}
			else
			{
				ok = isArc( m_sel ) && arcEditGeom( g );
			}
			if ( ok )
			{
				const std::vector<CCVector2d> ap = arcPoints( g.c, g.r, g.a0, g.sw );
				for ( size_t k = 0; k + 1 < ap.size(); ++k )
				{
					segment( ap[k], ap[k + 1], yellow, 2.0f );
				}
			}
		}
		// vložit vrchol: obě části ke kurzoru
		if ( m_mode == Mode::InsertVertex && m_step == 1 )
		{
			segment( m_fixed, m_cursor, yellow, 2.0f );
			segment( m_cursor, m_far2, yellow, 2.0f );
		}
		// polyline (oblouk) jako řada úseků
		auto polyline = [&]( const std::vector<CCVector2d>& pts, const CCVector2d& d, const ccColor::Rgb& col, float w )
		{
			Overlay o;
			o.color = col;
			o.width = w;
			for ( const CCVector2d& P : pts )
			{
				CCVector2d S;
				if ( localToScreen( P + d, S ) )
				{
					o.pts.push_back( S );
				}
			}
			if ( o.pts.size() >= 2 )
			{
				ovs.push_back( o );
			}
		};
		// oblouk: pomocné čáry a náhled
		if ( m_mode == Mode::Arc && !m_arcPts.empty() )
		{
			const ccColor::Rgb lc = toRgb( Drawing::displayColor( m_category, m_hidden ) );
			if ( m_arcPts.size() == 1 )
			{
				segment( m_arcPts[0], m_cursor, white, 1.0f );
			}
			else
			{
				if ( m_arcMethod == 2 )
				{
					segment( m_arcPts[1], m_arcPts[0], white, 1.0f ); // poloměr
					segment( m_arcPts[1], m_cursor, white, 1.0f );
				}
				else if ( m_arcMethod == 1 )
				{
					segment( m_arcPts[0], m_arcPts[1], white, 1.0f ); // tětiva
				}
				std::vector<CCVector2d> pts;
				if ( arcPreview( pts ) )
				{
					polyline( pts, CCVector2d( 0, 0 ), lc, 2.0f );
				}
			}
		}
		// rozdělit čarou: řezná čára + průsečíky
		if ( m_mode == Mode::BreakLine && m_step == 1 )
		{
			const ccColor::Rgb orange( 255, 160, 0 ); // ne červená – splývala s čarami výkresu
			segment( m_base, m_cursor, orange, 1.5f );
			const double r = 4.0 * pixelSize();
			for ( const auto& h : breakLineHits( m_base, m_cursor ) )
			{
				const CCVector2d& I = h.second;
				segment( I + CCVector2d( -r, -r ), I + CCVector2d( r, r ), orange, 2.0f );
				segment( I + CCVector2d( -r, r ), I + CCVector2d( r, -r ), orange, 2.0f );
			}
		}
		// převzít z reference: obdélník
		if ( m_mode == Mode::RefCopy && m_step == 1 )
		{
			const CCVector2d A = m_refCopyA;
			const CCVector2d C = m_cursor;
			const CCVector2d B( C.x, A.y );
			const CCVector2d D( A.x, C.y );
			segment( A, B, cyan, 1.0f );
			segment( B, C, cyan, 1.0f );
			segment( C, D, cyan, 1.0f );
			segment( D, A, cyan, 1.0f );
		}
		// kóta: náhled značky (hrot na kurzoru, nebo pevný hrot a strana podle kurzoru)
		if ( m_mode == Mode::Kota && !m_frame.plan )
		{
			const CCVector2d T = m_step == 1 ? CCVector2d( m_cursor.x, m_kotaTip.y ) : m_cursor;
			const int side = ( m_step == 1 && m_cursor.x < m_kotaTip.x ) ? -1 : 1;
			if ( m_step == 1 && std::abs( m_cursor.x - m_kotaTip.x ) > 1e-9 )
			{
				segment( m_kotaTip, T, cyan, 1.0f ); // odkud se výška bere
			}
			const KotaGeom g = kotaGeom( m_frame.to3D( T, false ), m_frame.U, m_frame.V, side, m_kotaFmt, m_kotaScale );
			for ( size_t k = 0; k + 1 < g.segs.size(); k += 2 )
			{
				segment( m_frame.toUV( g.segs[k] ), m_frame.toUV( g.segs[k + 1] ), cyan, 1.5f );
			}
		}
		// délková kóta: náhled
		if ( m_mode == Mode::Dim && m_hasCursor )
		{
			auto v = [this]( const CCVector2d& w ) { return m_frame.U * w.x + m_frame.V * w.y; };
			auto drawDim = [&]( const CCVector2d& A, const CCVector2d& B, const CCVector2d& L, const CCVector2d& D, double t )
			{
				const CCVector3d A3 = m_frame.to3D( A, false );
				const KotaGeom g = dimGeom( A3, A3 + v( B - A ), A3 + v( L - A ), v( D ), m_frame.U, m_frame.V, t, m_dimRound );
				for ( size_t k = 0; k + 1 < g.segs.size(); k += 2 )
				{
					segment( m_frame.toUV( g.segs[k] ), m_frame.toUV( g.segs[k + 1] ), cyan, 1.0f );
				}
				return g;
			};
			if ( m_step == 1 )
			{
				segment( m_dimA, m_cursor, cyan, 1.0f );
				dimLabelOn = true;
				dimLabelLen = std::abs( ( m_cursor - m_dimA ).dot( dimDirFor( m_dimA, m_cursor ) ) );
				dimLabelP = ( m_dimA + m_cursor ) * 0.5;
			}
			else if ( m_step == 2 )
			{
				dimPrev = drawDim( m_dimA, m_dimB, m_cursor, m_dimDir, std::numeric_limits<double>::quiet_NaN() );
				dimPrevOn = true;
				dimLabelOn = true;
				dimLabelLen = std::abs( ( m_dimB - m_dimA ).dot( m_dimDir ) );
				dimLabelP = ( m_dimA + m_dimB ) * 0.5;
			}
			else if ( m_step == 3 && m_dimWaitText )
			{
				const CCVector2d perp( -m_dimDir.y, m_dimDir.x );
				const CCVector2d A1 = m_dimPrevA + perp * ( m_dimL - m_dimPrevA ).dot( perp );
				dimPrev = drawDim( m_dimPrevA, m_dimPrevB, m_dimL, m_dimDir, ( m_cursor - A1 ).dot( m_dimDir ) );
				dimPrevOn = true;
			}
			else if ( m_step == 3 && !m_dimWaitText )
			{
				dimPrev = drawDim( m_dimA, m_cursor, m_dimL, m_dimDir, std::numeric_limits<double>::quiet_NaN() );
				dimPrevOn = true;
				dimLabelOn = true;
				dimLabelLen = std::abs( ( m_cursor - m_dimA ).dot( m_dimDir ) );
				dimLabelP = ( m_dimA + m_cursor ) * 0.5;
			}
		}
		// přesun / kopie jednoho oblouku
		if ( ( m_mode == Mode::Move || m_mode == Mode::Copy ) && m_step == 2 && m_selSet.empty() && isArc( m_sel ) )
		{
			polyline( polyPoints( m_sel ), m_cursor - m_base, yellow, 2.0f );
		}
		// přesun / kopie výběru
		if ( ( m_mode == Mode::Move || m_mode == Mode::Copy ) && m_step == 2 && !m_selSet.empty() )
		{
			const CCVector2d d = m_cursor - m_base;
			for ( ccPolyline* p : m_selSet )
			{
				CCVector2d a;
				CCVector2d b;
				if ( isArc( p ) )
				{
					polyline( polyPoints( p ), d, yellow, 2.0f );
					continue;
				}
				if ( lineEnds( p, a, b ) )
				{
					if ( dist( a, b ) < 1e-9 )
					{
						addMarker( ovs, a + d, SnapType::End, yellow );
					}
					else
					{
						segment( a + d, b + d, yellow, 2.0f );
					}
				}
			}
		}
	}

	// výběr: úchopy na koncích vybraných čar
	if ( m_mode == Mode::Select || ( ( m_mode == Mode::Move || m_mode == Mode::Copy ) && m_step < 2 ) )
	{
		for ( ccPolyline* p : m_selSet )
		{
			CCVector2d a;
			CCVector2d b;
			if ( !isArc( p ) && lineEnds( p, a, b ) )
			{
				for ( const CCVector2d& E : { a, b } )
				{
					CCVector2d S;
					if ( localToScreen( E, S ) )
					{
						const double h = 3.5 * m_win->getDevicePixelRatio();
						Overlay o;
						o.pts = { S + CCVector2d( -h, -h ), S + CCVector2d( h, -h ), S + CCVector2d( h, h ), S + CCVector2d( -h, h ), S + CCVector2d( -h, -h ) };
						o.color = ccColor::Rgb( 0, 160, 255 );
						o.width = 2.0f;
						ovs.push_back( o );
					}
				}
			}
		}
	}

	// okno výběru: zleva doprava modré (uvnitř), zprava doleva zelené čárkované (křížem)
	if ( ( m_mode == Mode::Select || m_mode == Mode::RefCopy || m_mode == Mode::ExtendTo ) && m_winDragging )
	{
		const QPointF g0 = m_win->toCornerGLCoordinates( m_winStart.x(), m_winStart.y() );
		const QPointF g1 = m_win->toCornerGLCoordinates( m_mousePos.x(), m_mousePos.y() );
		ccGLCameraParameters camera;
		m_win->getGLCameraParameters( camera );
		const double cx = camera.viewport[2] / 2.0;
		const double cy = camera.viewport[3] / 2.0;
		const CCVector2d c[4] = { CCVector2d( g0.x() - cx, g0.y() - cy ), CCVector2d( g1.x() - cx, g0.y() - cy ), CCVector2d( g1.x() - cx, g1.y() - cy ), CCVector2d( g0.x() - cx, g1.y() - cy ) };
		const bool inside = m_mousePos.x() >= m_winStart.x();
		const ccColor::Rgb wc = inside ? ccColor::Rgb( 70, 140, 255 ) : ccColor::Rgb( 60, 220, 90 );
		for ( int i = 0; i < 4; ++i )
		{
			const CCVector2d A = c[i];
			const CCVector2d B = c[( i + 1 ) % 4];
			if ( inside )
			{
				Overlay o;
				o.pts = { A, B };
				o.color = wc;
				o.width = 1.5f;
				ovs.push_back( o );
			}
			else
			{
				const double L = dist( A, B );
				const CCVector2d u = L > 0 ? ( B - A ) / L : CCVector2d( 0, 0 );
				for ( double t = 0; t < L; t += 12.0 )
				{
					Overlay o;
					o.pts = { A + u * t, A + u * std::min( L, t + 6.0 ) };
					o.color = wc;
					o.width = 1.5f;
					ovs.push_back( o );
				}
			}
		}
	}

	// náhled upravované čáry
	CCVector2d a;
	CCVector2d b;
	if ( m_mode != Mode::SectionDef && previewGeometry( a, b ) )
	{
		segment( a, b, yellow, 2.0f );
	}

	// popis místnosti: obrys klikaný po bodech (fialově), náhled úseku ke kurzoru a uzavření
	if ( ( m_mode == Mode::RoomLabel || ( m_mode == Mode::SectionDef && m_secReturn == 2 ) ) && !m_roomPlacing && !m_roomPoly.empty() )
	{
		const ccColor::Rgb mg( 220, 80, 220 );
		for ( size_t k = 0; k + 1 < m_roomPoly.size(); ++k )
		{
			segment( m_roomPoly[k], m_roomPoly[k + 1], mg, 2.0f );
		}
		if ( m_roomPolyDone )
		{
			segment( m_roomPoly.back(), m_roomPoly.front(), mg, 2.0f );
		}
		else if ( m_hasCursor )
		{
			segment( m_roomPoly.back(), m_cursor, mg, 1.0f );
			if ( m_roomPoly.size() >= 2 )
			{
				segment( m_cursor, m_roomPoly.front(), ccColor::Rgb( 230, 160, 230 ), 1.0f );
			}
		}
	}

	// popis místnosti: rámeček a texty za myší, odkazová čára
	if ( m_mode == Mode::RoomLabel && m_roomPlacing && m_hasCursor )
	{
		const ccColor::Rgb cy( 0, 200, 210 );
		const ccColor::Rgb mg( 220, 80, 220 );
		const RoomGeom g = roomGeom( m_cursor );
		const bool showLabel = !m_roomLab.leader || m_step == 2;
		if ( m_roomLab.leader )
		{
			const CCVector2d c0 = m_step == 0 ? m_cursor : m_lead0;
			const std::vector<CCVector2d> cp = circlePts( c0, 0.2 * g.h );
			for ( size_t k = 0; k + 1 < cp.size(); ++k )
			{
				segment( cp[k], cp[k + 1], mg, 1.5f );
			}
			if ( m_step >= 1 )
			{
				const CCVector2d b = m_step == 1 ? m_cursor : m_lead1;
				segment( m_lead0, b, cy, 1.0f );
				if ( m_step == 2 )
				{
					segment( m_lead1, g.leftMid, cy, 1.0f );
				}
			}
		}
		if ( showLabel )
		{
			for ( const auto& l : g.lines )
			{
				segment( l.first, l.second, cy, 1.5f );
			}
		}
	}

	// dveře: otvor, pak křídlo + oblouk + kóta na stranu podle kurzoru
	if ( ( m_mode == Mode::Door || m_mode == Mode::Opening ) && m_step >= 1 && m_hasCursor )
	{
		const ccColor::Rgb red( 255, 70, 70 );
		const ccColor::Rgb grey( 170, 170, 170 );
		const CCVector2d B = m_step == 1 ? m_cursor : m_secB;
		const double L = dist( m_base, B );
		if ( L > 1e-9 )
		{
			segment( m_base, B, grey, 1.0f );
			if ( m_step == 2 )
			{
				const CCVector2d u = ( B - m_base ) / L;
				CCVector2d n( -u.y, u.x );
				if ( ( m_cursor - m_base ).dot( n ) < 0 )
				{
					n = n * -1.0;
				}
				if ( m_mode == Mode::Door )
				{
					segment( m_base, m_base + n * L, red, 2.0f );
					const double a0 = std::atan2( n.y, n.x );
					const double sw = std::atan2( n.x * u.y - n.y * u.x, n.dot( u ) );
					const std::vector<CCVector2d> ap = arcPoints( m_base, L, a0, sw );
					for ( size_t k = 0; k + 1 < ap.size(); ++k )
					{
						segment( ap[k], ap[k + 1], red, 2.0f );
					}
				}
				const CCVector2d M = ( m_base + B ) * 0.5;
				segment( M - n * ( 0.10 * m_scale ), M + n * L, grey, 1.0f );
			}
		}
	}

	// definice řezu: čára řezu a šipky na stranu, kam se díváme
	if ( m_mode == Mode::SectionDef && m_step == 2 )
	{
		segment( m_base, m_secB, cyan, 2.0f );
		CCVector2d d = m_secB - m_base;
		if ( d.norm() > 1e-9 && m_hasCursor )
		{
			d.normalize();
			CCVector2d n( -d.y, d.x );
			if ( ( m_cursor - m_base ).dot( n ) < 0 )
			{
				n = n * -1.0;
			}
			addArrow( ovs, m_base, n, 40.0, cyan );
			addArrow( ovs, m_secB, n, 40.0, cyan );
		}
	}

	// stopa pomocného řezu (zůstává po založení, ruší pravé tlačítko)
	if ( m_auxKeep && m_frame.plan && !( m_mode == Mode::SectionDef && m_step > 0 ) )
	{
		const ccColor::Rgb mg( 255, 0, 255 );
		const CCVector2d A = m_frame.toUV( m_auxKA );
		const CCVector2d B = m_frame.toUV( m_auxKB );
		CCVector2d n = m_frame.toUV( m_auxKA + m_auxKN ) - A;
		segment( A, B, mg, 2.0f );
		if ( n.norm() > 1e-12 )
		{
			n.normalize();
			addArrow( ovs, A, n, 40.0, mg );
			addArrow( ovs, B, n, 40.0, mg );
		}
	}

	// čára z mračna: náhled k potvrzení (a posunutý konec předchozí čáry)
	if ( m_mode == Mode::CloudLine && m_clHas )
	{
		const ccColor::Rgb cl( 0, 230, 255 );
		segment( m_clA, m_clB, cl, 3.0f );
		addMarker( ovs, m_clA, SnapType::End, cl );
		addMarker( ovs, m_clB, SnapType::End, cl );
		for ( const ClJoin& j : m_clJoins )
		{
			segment( j.a, j.b, cl, 1.0f );
		}
	}
	// místnost / hromadně: náhled všech nalezených čar
	if ( ( m_mode == Mode::CloudRoom || m_mode == Mode::CloudBatch ) && !m_clBatch.empty() )
	{
		// aktuální fáze výrazně, další (méně jisté) tlumeně
		const int ph = batchPhase();
		const ccColor::Rgb cl( 0, 230, 255 );
		const ccColor::Rgb dim( 120, 120, 150 );
		for ( const CloudLines::Seg& sg : m_clBatch )
		{
			if ( sg.cls != ph )
			{
				segment( sg.a, sg.b, dim, 1.0f );
			}
		}
		for ( const CloudLines::Seg& sg : m_clBatch )
		{
			if ( sg.cls == ph )
			{
				segment( sg.a, sg.b, cl, 2.0f );
			}
		}
	}

	// dočasné položky vrstvy (popisky měření, posouvané texty)
	std::vector<RezLayer::Item> temp;
	CCVector3d upv = m_frame.V;
	if ( m_frame.plan )
	{
		const double a = viewAngle();
		upv = CCVector3d( -std::sin( a ), std::cos( a ), 0.0 );
	}
	if ( dimLabelOn && dimLabelLen > 1e-9 )
	{
		RezLayer::Item it;
		it.P = m_frame.to3D( dimLabelP );
		it.up = upv;
		it.text = QString::number( dimLabelLen / m_scale, 'f', 3 ).replace( '.', ',' ) + QStringLiteral( " m" );
		it.color = yellow;
		it.background = true;
		temp.push_back( it );
	}
	if ( dimPrevOn )
	{
		for ( int k = 0; k < dimPrev.texts.size(); ++k )
		{
			RezLayer::Item ti;
			ti.P = dimPrev.textPos[static_cast<size_t>( k )];
			ti.up = upv;
			ti.dir = dimPrev.textDir;
			ti.height = dimPrev.textH;
			ti.text = dimPrev.texts[k];
			ti.color = ccColor::Rgb( 0, 230, 230 );
			temp.push_back( ti );
		}
	}

	// měření (D): kóta s patkami a vzdáleností – během měření i výsledek
	if ( m_mode == Mode::Measure && ( m_measDone || ( m_step == 1 && m_hasCursor ) ) )
	{
		const CCVector2d A = m_measA;
		const CCVector2d B = m_measDone ? m_measB : m_cursor;
		const double L = dist( A, B );
		if ( L > 1e-9 )
		{
			const CCVector2d d = ( B - A ) / L;
			const CCVector2d n( -d.y, d.x );
			const double t = 6.0 * pixelSize();
			segment( A, B, yellow, 2.0f );
			for ( const CCVector2d& E : { A, B } )
			{
				segment( E - n * t, E + n * t, yellow, 2.0f );                                   // patka
				segment( E - ( d + n ) * ( t * 0.7 ), E + ( d + n ) * ( t * 0.7 ), yellow, 2.0f ); // šikmá čárka
			}
			// text kousek vedle čáry (ne přes ni): na stranu, kam text pokračuje (doprava na obrazovce),
			// u vodorovné čáry nad ni; odstup v pixelech → stejný při každém přiblížení
			const double va = m_frame.plan ? viewAngle() : 0.0;
			const CCVector2d scrR( std::cos( va ), std::sin( va ) );
			const CCVector2d scrU( -std::sin( va ), std::cos( va ) );
			CCVector2d side = n;
			const double nx = side.dot( scrR );
			if ( std::abs( nx ) < 0.2 )
			{
				side = side.dot( scrU ) >= 0.0 ? side : side * -1.0; // skoro vodorovná čára → nad ni
			}
			else if ( nx < 0.0 )
			{
				side = side * -1.0;
			}
			const double off = ( side.dot( scrU ) < -0.2 ? 26.0 : 12.0 ) * pixelSize(); // pod čarou počítat s výškou textu
			RezLayer::Item it;
			it.P = m_frame.to3D( ( A + B ) / 2.0 + side * off );
			it.up = upv;
			it.text = QString::number( L / m_scale, 'f', 3 ).replace( '.', ',' ) + QStringLiteral( " m" );
			it.color = yellow;
			it.background = true;
			temp.push_back( it );
		}
		if ( m_measDone )
		{
			addMarker( ovs, m_measA, SnapType::End, yellow );
			addMarker( ovs, m_measB, SnapType::End, yellow );
		}
	}

	// výška bodu mračna pod kurzorem
	if ( m_probeOn && m_probeHas )
	{
		RezLayer::Item it;
		it.P = m_probeP;
		it.marker = true;
		it.markerColor = ccColor::Rgb( 255, 140, 0 );
		it.up = upv;
		it.text = m_probeText;
		it.color = ccColor::Rgb( 255, 200, 90 );
		it.background = true;
		temp.push_back( it );
	}

	// otočení: paprsky ze středu a náhled otočených prvků
	if ( m_mode == Mode::Rotate && m_hasCursor && m_step >= 2 )
	{
		if ( m_step == 2 )
		{
			segment( m_base, m_cursor, yellow, 1.5f );
		}
		else
		{
			segment( m_base, m_rotRef, cyan, 1.5f );
			segment( m_base, m_cursor, yellow, 1.5f );
			const double ang = rotAngle();
			const double ca = std::cos( ang );
			const double sa = std::sin( ang );
			auto rot = [&]( const CCVector2d& P ) { const CCVector2d d = P - m_base; return m_base + CCVector2d( d.x * ca - d.y * sa, d.x * sa + d.y * ca ); };
			const double th = QSettings().value( QStringLiteral( "qRezy/userTextHeight" ), 0.125 ).toDouble() * m_scale;
			for ( ccPolyline* poly : rotTargets() )
			{
				if ( !poly || !lineExists( poly ) )
				{
					continue;
				}
				if ( isText( poly ) && !isSymbol( poly ) )
				{
					const CCVector2d P = m_frame.toUV( CCVector3d::fromArray( poly->getPoint( 0 )->u ) );
					const double a = ( poly->hasMetaData( "qRezy.textAng" ) ? poly->getMetaData( "qRezy.textAng" ).toDouble() : 0.0 ) + ang;
					RezLayer::Item it;
					it.P = m_frame.to3D( rot( P ) );
					it.up = upv;
					it.height = th;
					it.text = poly->getMetaData( "qRezy.text" ).toString();
					it.color = yellow;
					it.dir = m_frame.U * std::cos( a ) + m_frame.V * std::sin( a );
					temp.push_back( it );
					continue;
				}
				if ( isText( poly ) )
				{
					continue;
				}
				const std::vector<CCVector2d> pts = polyPoints( poly );
				for ( size_t k = 0; k + 1 < pts.size(); ++k )
				{
					segment( rot( pts[k] ), rot( pts[k + 1] ), yellow, 2.0f );
				}
			}
		}
	}

	// severka za myší
	if ( m_mode == Mode::PlaceText && m_placeNorth && m_hasCursor )
	{
		std::vector<std::vector<CCVector2d>> polys;
		buildNorth( m_cursor, true, &polys );
		for ( const auto& pl : polys )
		{
			for ( size_t k = 0; k + 1 < pl.size(); ++k )
			{
				segment( pl[k], pl[k + 1], yellow, 1.0f );
			}
		}
	}
	// trám: odkazová čára, podtržení a text za myší
	else if ( m_mode == Mode::PlaceText && m_placeBeam && m_hasCursor && !m_placeText.isEmpty() )
	{
		const BeamGeom g = beamGeom( m_step == 1 ? &m_beamA : nullptr, m_cursor );
		for ( size_t k = 0; k + 1 < g.line.size(); ++k )
		{
			segment( g.line[k], g.line[k + 1], yellow, 1.0f );
		}
		RezLayer::Item it;
		it.P = m_frame.to3D( g.textP );
		it.up = upv;
		it.height = QSettings().value( QStringLiteral( "qRezy/userTextHeight" ), 0.125 ).toDouble() * m_scale;
		it.text = m_placeText;
		it.color = yellow;
		it.dir = m_frame.U * std::cos( g.ang ) + m_frame.V * std::sin( g.ang );
		temp.push_back( it );
	}
	// ruční umístění textu z pomocného řezu: text na kurzoru
	else if ( m_mode == Mode::PlaceText && m_hasCursor && !m_placeText.isEmpty() )
	{
		RezLayer::Item it;
		it.P = m_frame.to3D( placeOrigin( m_cursor ) );
		it.up = upv;
		it.height = QSettings().value( QStringLiteral( "qRezy/userTextHeight" ), 0.125 ).toDouble() * m_scale;
		it.text = m_placeText;
		it.color = yellow;
		it.dir = m_frame.U * std::cos( m_placeAng ) + m_frame.V * std::sin( m_placeAng );
		temp.push_back( it );
	}

	// popis místnosti: texty za myší
	if ( m_mode == Mode::RoomLabel && m_roomPlacing && m_hasCursor && ( !m_roomLab.leader || m_step == 2 ) )
	{
		const RoomGeom g = roomGeom( m_cursor );
		const CCVector3d R3 = m_frame.to3D( g.R, false ) - m_frame.to3D( CCVector2d( 0, 0 ), false );
		const CCVector3d U3 = m_frame.to3D( g.U, false ) - m_frame.to3D( CCVector2d( 0, 0 ), false );
		for ( const RoomGeom::Txt& t : g.texts )
		{
			RezLayer::Item it;
			it.P = m_frame.to3D( t.P );
			it.up = U3;
			it.dir = R3;
			it.height = g.h * t.factor;
			it.text = t.s;
			it.color = t.level == 13 ? ccColor::Rgb( 220, 80, 220 ) : ccColor::Rgb( 0, 200, 210 );
			temp.push_back( it );
		}
	}

	// přesun / kopie: posouvané texty a kóty u kurzoru
	if ( ( m_mode == Mode::Move || m_mode == Mode::Copy ) && m_step == 2 && m_hasCursor )
	{
		const CCVector3d shift = m_frame.to3D( m_cursor, false ) - m_frame.to3D( m_base, false );
		std::vector<ccPolyline*> moving = m_selSet;
		if ( moving.empty() && m_sel )
		{
			moving.push_back( m_sel );
		}
		const double th = QSettings().value( QStringLiteral( "qRezy/userTextHeight" ), 0.125 ).toDouble() * m_scale;
		for ( ccPolyline* poly : moving )
		{
			if ( !poly || !isText( poly ) || poly->size() == 0 )
			{
				continue;
			}
			if ( isSymbol( poly ) )
			{
				const KotaGeom g = symGeom( poly );
				RezLayer::Item li;
				for ( const CCVector3d& Q : g.segs )
				{
					li.segs.push_back( Q + shift );
				}
				li.color = yellow;
				temp.push_back( li );
				for ( int k = 0; k < g.texts.size(); ++k )
				{
					RezLayer::Item ti;
					ti.P = g.textPos[static_cast<size_t>( k )] + shift;
					ti.up = upv;
					ti.dir = g.textDir;
					ti.height = g.textH;
					ti.text = g.texts[k];
					ti.color = yellow;
					temp.push_back( ti );
				}
				continue;
			}
			RezLayer::Item it;
			it.P = CCVector3d::fromArray( poly->getPoint( 0 )->u ) + shift;
			it.up = upv;
			it.height = poly->hasMetaData( "qRezy.textHL" ) ? poly->getMetaData( "qRezy.textHL" ).toDouble() : th;
			it.text = poly->getMetaData( "qRezy.text" ).toString();
			it.color = yellow;
			if ( poly->hasMetaData( "qRezy.textAng" ) )
			{
				const double a = poly->getMetaData( "qRezy.textAng" ).toDouble();
				it.dir = m_frame.U * std::cos( a ) + m_frame.V * std::sin( a );
			}
			temp.push_back( it );
		}
	}
	if ( m_layer )
	{
		const bool had = !m_layer->temp.empty();
		m_layer->temp = temp;
		if ( had || !temp.empty() )
		{
			m_layer->prepareDisplayForRefresh();
		}
	}

	// značka uchopení
	if ( m_hasCursor && m_cursorSnap != SnapType::None )
	{
		addMarker( ovs, m_cursor, m_cursorSnap, ccColor::Rgb( 255, 200, 0 ) );
	}

	// nitkový kříž ±45 px (jako AutoCAD), na světlém pozadí černý
	if ( m_hasCursor )
	{
		const ccColor::Rgbub& bg = ccGui::Parameters().backgroundCol;
		const double lum = 0.299 * bg.r + 0.587 * bg.g + 0.114 * bg.b;
		const ccColor::Rgb cc = ( lum > 140.0 ) ? ccColor::Rgb( 0, 0, 0 ) : ccColor::Rgb( 255, 255, 255 );
		const QPointF g = m_win->toCornerGLCoordinates( m_mousePos.x(), m_mousePos.y() );
		ccGLCameraParameters camera;
		m_win->getGLCameraParameters( camera );
		const CCVector2d C( g.x() - camera.viewport[2] / 2.0, g.y() - camera.viewport[3] / 2.0 );
		const double r = CrossPixels * m_win->getDevicePixelRatio();
		Overlay h;
		h.pts = { C + CCVector2d( -r, 0 ), C + CCVector2d( r, 0 ) };
		h.color = cc;
		ovs.push_back( h );
		Overlay v;
		v.pts = { C + CCVector2d( 0, -r ), C + CCVector2d( 0, r ) };
		v.color = cc;
		ovs.push_back( v );
		if ( pickingCursor() )
		{
			const double q = PickBoxPixels * m_win->getDevicePixelRatio();
			Overlay box;
			box.pts = { C + CCVector2d( -q, -q ), C + CCVector2d( q, -q ), C + CCVector2d( q, q ), C + CCVector2d( -q, q ), C + CCVector2d( -q, -q ) };
			box.color = cc;
			ovs.push_back( box );
			// s Ctrl znaménko + / − (přidat / ubrat z výběru)
			if ( m_mode == Mode::Select && ( QApplication::keyboardModifiers() & Qt::ControlModifier ) )
			{
				ccPolyline* under = pickLine( m_mousePos );
				const bool minus = under && isSelected( under );
				const double s0 = 4.0 * m_win->getDevicePixelRatio();
				const CCVector2d M = C + CCVector2d( 3 * s0, 3 * s0 );
				Overlay hz;
				hz.pts = { M + CCVector2d( -s0, 0 ), M + CCVector2d( s0, 0 ) };
				hz.color = cc;
				hz.width = 2.0f;
				ovs.push_back( hz );
				if ( !minus )
				{
					Overlay vt;
					vt.pts = { M + CCVector2d( 0, -s0 ), M + CCVector2d( 0, s0 ) };
					vt.color = cc;
					vt.width = 2.0f;
					ovs.push_back( vt );
				}
			}
		}
	}

	setOverlays( ovs );
}

void DrawTool::redrawOverlay()
{
	// jen kurzor a náhled (temp, překryvné čáry) – vrstva kresby se znovu nesestavuje
	PerfScope perf_( "redrawOverlay" );
	if ( m_win )
	{
		m_win->redraw( true, false );
	}
}

void DrawTool::redraw2D()
{
	PerfScope perf_( "redraw2D" );
	if ( m_win )
	{
		refreshLayer();
		m_win->redraw( true, false );
	}
}

void DrawTool::redraw3D()
{
	PerfScope perf_( "redraw3D" );
	if ( m_win )
	{
		refreshLayer();
		if ( linesParked() )
		{
			// čáry kreslí vrstva Řezů – mračno (3D vrstva CloudCompare) se kvůli čárám nepřekresluje
			m_win->redraw( true, false );
			return;
		}
		m_win->deprecate3DLayer(); // jinak se po Zpět / mazání může ukázat starý obraz
		m_win->redraw( false, false );
	}
}

void DrawTool::parkLines()
{
	if ( !lineLayerActive() )
	{
		if ( m_layer )
		{
			m_layer->linesDisplay = nullptr;
		}
		return;
	}
	ensureParkWin();
	if ( !m_parkWin )
	{
		return;
	}
	m_layer->linesDisplay = m_parkWin;
	ccHObject* group = drawingGroup( false );
	if ( !group )
	{
		return;
	}
	bool fromMain = false;
	for ( unsigned i = 0; i < group->getChildrenNumber(); ++i )
	{
		ccHObject* ch = group->getChild( i );
		if ( !ch || !ch->isA( CC_TYPES::POLY_LINE ) || ch->getDisplay() == m_parkWin )
		{
			continue;
		}
		fromMain = fromMain || ch->getDisplay() == m_win;
		ch->setDisplay( m_parkWin ); // jen čára – vrcholy (vypnuté) zůstávají
	}
	if ( fromMain )
	{
		m_win->deprecate3DLayer(); // jednou: čáry z obrázku 3D vrstvy CloudCompare pryč
	}
}

void DrawTool::unparkLines()
{
	if ( !m_parkWin || !m_win )
	{
		return;
	}
	if ( m_layer )
	{
		m_layer->linesDisplay = nullptr;
	}
	ccHObject* group = drawingGroup( false );
	if ( !group )
	{
		return;
	}
	bool any = false;
	for ( unsigned i = 0; i < group->getChildrenNumber(); ++i )
	{
		ccHObject* ch = group->getChild( i );
		if ( ch && ch->isA( CC_TYPES::POLY_LINE ) && ch->getDisplay() == m_parkWin )
		{
			ch->setDisplay( m_win );
			any = true;
		}
	}
	if ( any )
	{
		m_win->deprecate3DLayer();
	}
}

void DrawTool::prepareNewLine( ccPolyline* poly )
{
	if ( poly && lineLayerActive() && m_parkWin )
	{
		poly->setDisplay( m_parkWin );
	}
}

void DrawTool::setLineLayer( bool on )
{
	m_lineLayerOn = on;
	QSettings().setValue( QStringLiteral( "qRezy/lineLayer" ), on );
	if ( m_win )
	{
		if ( on )
		{
			refreshLayer(); // čáry přejdou do vrstvy Řezů
		}
		else
		{
			unparkLines();
			refreshLayer();
		}
		m_win->deprecate3DLayer();
		m_win->redraw( false, false );
	}
	m_flash = on ? QStringLiteral( "Rychlé kreslení čar ZAPNUTO (Ctrl+F12)" ) : QStringLiteral( "Rychlé kreslení čar VYPNUTO – čáry kreslí CloudCompare jako dřív (Ctrl+F12)" );
	updateStatus();
	Q_EMIT lineLayerChanged( on );
}

void DrawTool::keepCrossCursor()
{
	// systémový kurzor skrytý, nitkový kříž kreslíme sami (updateTip)
	if ( m_win )
	{
		m_win->setWindowCursor( Qt::BlankCursor );
	}
}

void DrawTool::showToolMenu( int group )
{
	struct Item
	{
		int key;
		const char* label;
		bool enabled;
		Mode mode;
	};
	std::vector<Item> items;
	QString title;
	if ( group == 3 )
	{
		title = QStringLiteral( "Manipulace" );
		items = {
			{ 1, "Kopie  (Copy)", true, Mode::Copy },
			{ 2, "Přesun  (Move)", true, Mode::Move },
			{ 3, "Měřítko  (Scale)", false, Mode::Line },
			{ 4, "Otočit  (Rotate, 3 body)", true, Mode::Rotate },
			{ 5, "Zrcadlit  (Mirror)", false, Mode::Line },
			{ 6, "Pole  (Array)", false, Mode::Line },
			{ 7, "Zarovnat  (Align By Edge)", false, Mode::Line },
			{ 8, "Protáhnout  (Stretch)", false, Mode::Line },
			{ 9, "Rovnoběžně  (Move Parallel)", true, Mode::Offset },
			{ 0, "Přisunout  (Move To Contact)", false, Mode::Line },
		};
	}
	else if ( group == Qt::Key_A )
	{
		title = QStringLiteral( "Text" );
		items = {
			{ Qt::Key_A, "Nový text  (Place Text)", true, Mode::Text },
			{ Qt::Key_B, "Upravit text  (Edit Text)", true, Mode::EditText },
		};
	}
	else
	{
		title = QStringLiteral( "Úpravy" );
		items = {
			{ 1, "Upravit prvek  (Modify Element)", true, Mode::Modify },
			{ 2, "Rozdělit  (Break Element)", true, Mode::Break },
			{ 3, "Prodloužit/zkrátit  (Extend Line)", true, Mode::Extend },
			{ 4, "Roh  (Trim To Intersection)", true, Mode::Corner },
			{ 5, "Oříznout k prvku  (Trim To Element)", true, Mode::Trim },
			{ 6, "Rozdělit čarou  (řezná čára přes více čar)", true, Mode::BreakLine },
			{ 7, "Vložit vrchol  (Insert Vertex)", true, Mode::InsertVertex },
			{ 8, "Smazat vrchol  (Delete Vertex)", true, Mode::DeleteVertex },
			{ 9, "Prodloužit k čáře  (výběr čar → cílová čára)", true, Mode::ExtendTo },
			{ 0, "Parabolické zaoblení  (Parabolic Fillet)", false, Mode::Line },
			{ Qt::Key_Q, "Zkosit  (Chamfer)", false, Mode::Line },
		};
	}
	KeyMenu menu( qobject_cast<QWidget*>( m_winObject ) );
	menu.setTitle( title );
	QAction* head = menu.addAction( QStringLiteral( "%1 (%2)" ).arg( title, group == Qt::Key_A ? QStringLiteral( "A" ) : QString::number( group ) ) );
	head->setEnabled( false );
	menu.addSeparator();
	for ( const Item& it : items )
	{
		const QString key = ( it.key >= Qt::Key_A && it.key <= Qt::Key_Z ) ? QString( QChar( it.key ) ) : QString::number( it.key );
		QAction* a = menu.addAction( QStringLiteral( "%1\t%2" ).arg( QString::fromUtf8( it.label ), key ) );
		a->setEnabled( it.enabled );
		const Mode m = it.mode;
		connect( a, &QAction::triggered, this, [this, m]() { setMode( m ); } );
		menu.keys.push_back( { it.key, a } );
	}
	menu.exec( QCursor::pos() );
	keepCrossCursor();
}

void DrawTool::showPin( const CCVector3d& P )
{
	m_pin3 = P;
	m_hasPin = true;
	refreshLayer();
	// posunout okno, aby byl špendlík uprostřed
	const QWidget* w = qobject_cast<const QWidget*>( m_winObject );
	if ( m_win && w )
	{
		ccGLCameraParameters cam;
		m_win->getGLCameraParameters( cam );
		CCVector3d S;
		if ( cam.project( P, S ) )
		{
			const double dpr = m_win->getDevicePixelRatio();
			const double sx = S.x / dpr;
			const double sy = ( cam.viewport[3] - S.y ) / dpr;
			panBy( QPoint( static_cast<int>( std::lround( w->width() / 2.0 - sx ) ), static_cast<int>( std::lround( w->height() / 2.0 - sy ) ) ) );
		}
	}
	redraw2D();
}

void DrawTool::clearPin()
{
	if ( m_hasPin )
	{
		m_hasPin = false;
		refreshLayer();
		redraw2D();
	}
}

bool DrawTool::viewCenter( CCVector3d& out ) const
{
	const QWidget* w = qobject_cast<const QWidget*>( m_winObject );
	CCVector2d P;
	if ( !w || !screenToLocal( QPoint( w->width() / 2, w->height() / 2 ), P ) )
	{
		return false;
	}
	out = m_frame.to3D( P, false );
	return true;
}

void DrawTool::panBy( const QPoint& d )
{
	if ( !m_win || d.isNull() )
	{
		return;
	}
	const double px = m_win->computeActualPixelSize() * m_win->getDevicePixelRatio();
	CCVector3d u( d.x() * px, -d.y() * px, 0.0 );
	if ( m_win->getViewportParameters().objectCenteredView )
	{
		u = -u;
	}
	m_win->moveCamera( u );
	m_win->redraw();
}

bool DrawTool::pickingCursor() const
{
	// čtvereček pro výběr čáry
	switch ( m_mode )
	{
	case Mode::Delete:
	case Mode::DeleteVertex:
	case Mode::ExtendTo:
		return true;
	case Mode::Select:
	case Mode::Modify:
	case Mode::InsertVertex:
		return m_step == 0;
	case Mode::Move:
	case Mode::Copy:
		return m_step == 0 && m_selSet.empty();
	case Mode::Offset:
	case Mode::Extend:
	case Mode::Break:
		return m_step == 0;
	case Mode::Corner:
	case Mode::Trim:
		return m_step <= 1;
	default:
		return false;
	}
}

void DrawTool::updateStatus()
{
	PerfScope perf_( "updateStatus" );
	QString prompt;
	switch ( m_mode )
	{
	case Mode::Line:
		prompt = m_chain.empty() ? QStringLiteral( "Čára: první bod" ) : QStringLiteral( "Čára: další bod nebo délka (reset = konec)" );
		break;
	case Mode::Delete:
		prompt = QStringLiteral( "Mazání: klikněte na čáru" );
		break;
	case Mode::RotateView:
		prompt = m_step == 0 ? QStringLiteral( "Natočení pohledu: první bod (směr 1. → 2. bod bude vodorovně doprava)" )
		                     : QStringLiteral( "Natočení pohledu: druhý bod" );
		break;
	case Mode::Measure:
	{
		if ( m_measDone || m_step == 1 )
		{
			const CCVector2d B = m_measDone ? m_measB : m_cursor;
			const CCVector2d d = B - m_measA;
			const bool plan = m_frame.plan;
			const double ang = std::atan2( d.y, d.x ) * RadToDeg;
			prompt = QStringLiteral( "Měření: %1 m   (%2 %3 m, %4 %5 m, úhel %6°)" )
			             .arg( num( d.norm() / m_scale ) )
			             .arg( plan ? QStringLiteral( "ΔX" ) : QStringLiteral( "vodorovně" ) )
			             .arg( num( d.x / m_scale ) )
			             .arg( plan ? QStringLiteral( "ΔY" ) : QStringLiteral( "výškově" ) )
			             .arg( num( d.y / m_scale ) )
			             .arg( QString::number( ang, 'f', 2 ).replace( '.', ',' ) );
			if ( m_measDone )
				prompt += QStringLiteral( "  –  další klik = nové měření" );
		}
		else
		{
			prompt = QStringLiteral( "Měření: první bod" );
		}
		break;
	}
	case Mode::Door:
		prompt = m_step == 0 ? QStringLiteral( "Dveře: bod závěsu (konec otvoru, kde jsou dveře)" )
		       : m_step == 1 ? QStringLiteral( "Dveře: druhý konec otvoru (kde dosedne oblouk)" )
		                     : QStringLiteral( "Dveře: klikněte na stranu, kam se otevírají" );
		if ( m_step == 0 && m_doorPend && m_doorKind == 0 )
		{
			prompt = QStringLiteral( "Dveře čekají na výšku – změřte v pomocném řezu a Enter (znovu = přepíše), C = nový pomocný řez, pravé = ukončit; nebo klik = další dveře" );
		}
		break;
	case Mode::RoomLabel:
		if ( m_roomPlacing )
		{
			prompt = !m_roomLab.leader ? QStringLiteral( "Popis místnosti %1: klikněte, kam popis umístit (pravé = s odkazovou čarou)" ).arg( m_roomLab.number )
			       : m_step == 0       ? QStringLiteral( "Popis místnosti %1: klikněte kroužek (v místnosti; pravé = popis za myší)" ).arg( m_roomLab.number )
			       : m_step == 1       ? QStringLiteral( "Popis místnosti %1: klikněte lom odkazové čáry (pravé = zpět)" ).arg( m_roomLab.number )
			                           : QStringLiteral( "Popis místnosti %1: klikněte, kam popis umístit (pravé = zpět)" ).arg( m_roomLab.number );
		}
		else
		{
			prompt = m_roomPolyDone && m_doorPend && m_doorKind == 2
			           ? QStringLiteral( "Popis místnosti: výměra %1 m² – v pomocném řezu klikněte podlahu a strop, Enter (C = nový pomocný řez, pravé = ukončit, klik do půdorysu = nový obrys)" ).arg( m_roomArea, 0, 'f', 2 )
			       : m_roomPoly.empty() ? QStringLiteral( "Popis místnosti: klikejte body obrysu místnosti (pravé = zpět o bod)" )
			                            : QStringLiteral( "Popis místnosti: další bod obrysu, klik na první bod nebo Enter = uzavřít (%1 bodů, pravé = zpět o bod)" ).arg( m_roomPoly.size() );
		}
		break;
	case Mode::Opening:
		prompt = m_step == 0 ? QStringLiteral( "Okno: první konec otvoru" )
		       : m_step == 1 ? QStringLiteral( "Okno: druhý konec otvoru" )
		                     : QStringLiteral( "Okno: klikněte na stranu, kam půjde kóta (do místnosti)" );
		if ( m_step == 0 && m_doorPend && m_doorKind == 1 )
		{
			prompt = QStringLiteral( "Okno čeká na výšku – změřte v pomocném řezu a Enter (znovu = přepíše), C = nový pomocný řez, pravé = ukončit; nebo klik = další okno" );
		}
		break;
	case Mode::SectionDef:
	{
		const QString n = m_defKind == 1 ? QStringLiteral( "Nový pohled" ) : m_defKind == 2 ? QStringLiteral( "Pomocný řez" ) : QStringLiteral( "Nový řez" );
		prompt = m_step == 0 ? n + QStringLiteral( ": první bod roviny" )
		       : m_step == 1 ? n + QStringLiteral( ": druhý bod roviny" )
		                     : n + QStringLiteral( ": klikněte na stranu, KAM se díváte (šipky)" );
		if ( m_secReturn != 0 )
		{
			prompt += m_secReturn == 1 ? QStringLiteral( " – pro okno (Enter = kolmo přes střed, Esc = bez řezu)" )
			        : m_secReturn == 3 ? QStringLiteral( " – pro dveře (Enter = kolmo přes střed, Esc = bez řezu)" )
			                           : QStringLiteral( " – pro popis místnosti (Enter = přes těžiště, Esc = bez řezu)" );
		}
	}
		break;
	case Mode::Move:
	case Mode::Copy:
	{
		const QString n = m_mode == Mode::Move ? QStringLiteral( "Přesun" ) : QStringLiteral( "Kopie" );
		if ( m_step == 0 )
			prompt = n + QStringLiteral( ": vyberte čáru" );
		else if ( m_step == 1 )
			prompt = n + QStringLiteral( ": výchozí bod" );
		else
			prompt = n + QStringLiteral( ": cílový bod nebo vzdálenost" );
		break;
	}
	case Mode::Offset:
		prompt = m_step == 0 ? QStringLiteral( "Rovnoběžně: vyberte čáru" )
		                     : ( m_offsetDist > 0.0 ? QStringLiteral( "Rovnoběžně %1 m: klikněte na stranu (nebo napište jinou vzdálenost)" ).arg( num( m_offsetDist ) )
		                                            : QStringLiteral( "Rovnoběžně: bod, kudy má kopie vést, nebo vzdálenost" ) );
		break;
	case Mode::Extend:
		prompt = m_step == 0 ? QStringLiteral( "Prodloužit/zkrátit: klikněte na čáru u konce, který se má změnit" )
		                     : QStringLiteral( "Prodloužit/zkrátit: nový konec nebo celková délka" );
		break;
	case Mode::Corner:
		prompt = m_step == 0 ? QStringLiteral( "Roh: klikněte na první čáru (na část, která zůstane)" )
		                     : QStringLiteral( "Roh: klikněte na druhou čáru" );
		break;
	case Mode::Break:
		prompt = m_step == 0 ? QStringLiteral( "Rozdělit: první bod na čáře" )
		                     : QStringLiteral( "Rozdělit: druhý bod – část mezi body se smaže (stejný bod = jen rozdělit)" );
		break;
	case Mode::Text:
		prompt = QStringLiteral( "Text: klikněte, kam text vložit (levý dolní roh)" );
		break;
	case Mode::EditText:
		prompt = QStringLiteral( "Upravit text: klikněte na text" );
		break;
	case Mode::Rotate:
		if ( m_step == 0 )
			prompt = QStringLiteral( "Otočit: klikněte na prvek (nebo nejdřív vyberte víc prvků)" );
		else if ( m_step == 1 )
			prompt = QStringLiteral( "Otočit: střed otáčení" );
		else if ( m_step == 2 )
			prompt = QStringLiteral( "Otočit: výchozí směr (bod)" );
		else
			prompt = QStringLiteral( "Otočit: cílový směr (bod) – úhel %1°" ).arg( QString::number( rotAngle() * 57.29577951308232, 'f', 2 ).replace( '.', ',' ) );
		break;
	case Mode::PlaceText:
		prompt = m_placeNorth ? QStringLiteral( "Severka: klikněte, kam ji umístit (natočená na skutečný sever; Esc = zrušit)" )
		       : !m_placeBeam ? QStringLiteral( "Umístit text „%1“: klikněte do půdorysu (Esc = zrušit)" ).arg( m_placeText )
		       : m_step == 0  ? QStringLiteral( "Trám „%1“: klikněte začátek odkazové čáry (u trámu), Esc = zrušit" ).arg( m_placeText )
		                      : QStringLiteral( "Trám „%1“: klikněte lom – text nad vodorovnou čarou (pravé = zpět)" ).arg( m_placeText );
		break;
	case Mode::BreakLine:
		prompt = m_step == 0 ? QStringLiteral( "Rozdělit čarou: první bod řezné čáry" )
		                     : QStringLiteral( "Rozdělit čarou: druhý bod – protnuté čáry se rozdělí (%1)" ).arg( m_hasCursor ? breakLineHits( m_base, m_cursor ).size() : 0 );
		break;
	case Mode::RefCopy:
		prompt = m_refSel.empty() ? QStringLiteral( "Převzít z reference: vyberte čáry reference – klik, Ctrl+klik, okno tažením (zleva = uvnitř, zprava = křížem)" )
		                          : QStringLiteral( "Převzít z reference: vybráno %1 – Enter = zkopírovat do výkresu, Ctrl+klik = přidat/odebrat, pravé = zrušit" ).arg( m_refSel.size() );
		break;
	case Mode::Dim:
	{
		static const char* orient[] = { "zarovnaná", "vodorovně", "svisle" };
		const QString o = QString::fromUtf8( orient[m_dimOrient] );
		if ( m_dimWaitText )
			prompt = QStringLiteral( "Kóta: klikněte, kam dát text (podél kótovací čáry)" );
		else if ( m_step == 0 )
			prompt = QStringLiteral( "Kóta délková (%1, po %2 mm): první bod" ).arg( o ).arg( m_dimRound );
		else if ( m_step == 1 )
			prompt = QStringLiteral( "Kóta délková (%1): druhý bod" ).arg( o );
		else if ( m_step == 2 )
			prompt = QStringLiteral( "Kóta délková: poloha kótovací čáry" );
		else
			prompt = QStringLiteral( "Kóta délková: další bod řetězu (pravé = konec)" );
		break;
	}
	case Mode::Info:
		prompt = QStringLiteral( "Informace: klikněte na prvek – údaje se ukážou v okně (hladina, typ, délka, body…)" );
		break;
	case Mode::Pin:
		prompt = QStringLiteral( "Špendlík: klikněte na místo – ukáže se ve 3D náhledu (také prostřední klik kdekoli)" );
		break;
	case Mode::Kota:
	{
		static const char* fm[] = { "Bpv", "místní", "oboje" };
		if ( m_frame.plan )
		{
			prompt = QStringLiteral( "Kóta: jen v řezu nebo pohledu" );
			break;
		}
		const CCVector2d T = m_step == 1 ? m_kotaTip : m_cursor;
		const KotaGeom g = kotaGeom( m_frame.to3D( T ), m_frame.U, m_frame.V, 1, 2, m_kotaScale );
		prompt = ( m_step == 0 ? QStringLiteral( "Kóta (%1, 1:%2): klikněte na bod, odkud se bere výška" ) : QStringLiteral( "Kóta (%1, 1:%2): klikněte, kam kótu umístit (jen vodorovně; poliček na stranu od bodu)" ) )
		             .arg( QString::fromUtf8( fm[m_kotaFmt] ) ).arg( m_kotaScale );
		if ( m_hasCursor || m_step == 1 )
		{
			prompt += QStringLiteral( "  |  %1  (%2 Bpv)" ).arg( g.texts.value( 0 ), g.texts.value( 1 ) );
		}
		break;
	}
	case Mode::Select:
		prompt = m_step == 1 ? QStringLiteral( "Úchop: nové místo konce čáry (nebo délka)" )
		                     : QStringLiteral( "Výběr: klik = vybrat, Ctrl+klik = přidat/ubrat, okno tažením (zleva = uvnitř, zprava = křížem); úchop na konci = přesun konce. Vybráno: %1" ).arg( m_selSet.size() );
		break;
	case Mode::Modify:
		prompt = m_step == 0 ? QStringLiteral( "Upravit prvek: klikněte na čáru u konce, který se má přesunout" )
		                     : QStringLiteral( "Upravit prvek: nové místo konce (nebo délka)" );
		break;
	case Mode::InsertVertex:
		prompt = m_step == 0 ? QStringLiteral( "Vložit vrchol: klikněte na čáru" )
		                     : QStringLiteral( "Vložit vrchol: umístěte nový vrchol" );
		break;
	case Mode::DeleteVertex:
		prompt = QStringLiteral( "Smazat vrchol: klikněte na spoj dvou čar" );
		break;
	case Mode::ExtendTo:
		prompt = m_step == 0 ? QStringLiteral( "Prodloužit k čáře: vyberte čáry (klik přidá / odebere, okno tažením), Enter nebo pravé = hotovo (vybráno %1)" ).arg( m_selSet.size() )
		                     : QStringLiteral( "Prodloužit k čáře: klikněte na cílovou čáru (%1 čar se prodlouží / zkrátí); pravé = zpět k výběru" ).arg( m_selSet.size() );
		break;
	case Mode::Trim:
		prompt = m_step == 0 ? QStringLiteral( "Oříznout k prvku: vyberte hraniční čáru" )
		                     : QStringLiteral( "Oříznout k prvku: klikněte na čáry (na část, která zůstane); reset = nová hranice" );
		break;
	case Mode::Arc:
	{
		static const char* names[] = { "začátek – střed oblouku – konec", "začátek – konec – střed oblouku", "začátek – střed kružnice – konec" };
		const QString n = QStringLiteral( "Oblouk (%1)" ).arg( QString::fromUtf8( names[m_arcMethod] ) );
		if ( m_arcPts.empty() )
			prompt = n + QStringLiteral( ": začátek" );
		else if ( m_arcPts.size() == 1 )
			prompt = n + ( m_arcMethod == 0 ? QStringLiteral( ": bod na oblouku (střed oblouku)" ) : m_arcMethod == 1 ? QStringLiteral( ": konec" ) : QStringLiteral( ": střed kružnice" ) );
		else
			prompt = n + ( m_arcMethod == 0 ? QStringLiteral( ": konec" ) : m_arcMethod == 1 ? QStringLiteral( ": bod na oblouku (střed oblouku)" ) : QStringLiteral( ": konec (směr podle pohybu myši)" ) );
		std::vector<CCVector2d> pts;
		if ( arcPreview( pts ) && pts.size() >= 3 )
		{
			CCVector2d C;
			if ( circleFrom3( pts.front(), pts[pts.size() / 2], pts.back(), C ) )
			{
				prompt += QStringLiteral( "  |  poloměr %1 m" ).arg( num( dist( C, pts.front() ) / m_scale ) );
			}
		}
		break;
	}
	case Mode::CloudLine:
		prompt = m_clHas ? QStringLiteral( "Čára z mračna: %1 m – klik na čáru nebo Enter = potvrdit, klik jinam = potvrdit a další, pravé = zahodit%2" )
		                       .arg( num( dist( m_clA, m_clB ) / m_scale ), m_clJoin ? QStringLiteral( " (napojí se v rohu)" ) : QString() )
		                 : QStringLiteral( "Čára z mračna: klikněte k bodům řezu (na líc zdi)" );
		break;
	case Mode::CloudRoom:
		prompt = !m_clBatch.empty() ? roomPrompt()
		                            : QStringLiteral( "Místnost: klikněte dovnitř místnosti (plátek nejlépe u stropu – bez oken a dveří)" );
		break;
	case Mode::CloudBatch:
		prompt = !m_clBatch.empty() ? batchPrompt()
		                            : QStringLiteral( "Hromadně: klik = hledat čáry v celém plátku" );
		break;
	}

	if ( !m_flash.isEmpty() )
	{
		prompt = m_flash;
		m_flash.clear();
	}
	QString s = prompt;
	s += QStringLiteral( "\nHladina: %1%2" ).arg( Drawing::categoryName( m_category ), m_hidden ? QStringLiteral( " – zakrytá" ) : QString() );
	if ( m_ortho )
	{
		s += QStringLiteral( "  |  ORTO" );
	}
	if ( m_perpLock )
	{
		s += QStringLiteral( "  |  KOLMO na předchozí úsek" );
	}
	if ( m_hasCursor && m_cursorSnap != SnapType::None )
	{
		s += QStringLiteral( "  |  uchopení: %1" ).arg( snapName( m_cursorSnap ) );
	}
	const CCVector2d* from = nullptr;
	if ( m_mode == Mode::Line && !m_chain.empty() )
	{
		from = &m_chain.back();
	}
	else if ( ( m_mode == Mode::Move || m_mode == Mode::Copy ) && m_step == 2 )
	{
		from = &m_base;
	}
	if ( !from && ( m_mode == Mode::Modify || m_mode == Mode::Select ) && m_step == 1 )
	{
		from = &m_fixed;
	}
	if ( from && m_hasCursor )
	{
		s += QStringLiteral( "  |  délka %1 m" ).arg( num( ( m_cursor - *from ).norm() / m_scale ) );
	}
	CCVector2d a;
	CCVector2d b;
	if ( previewGeometry( a, b ) )
	{
		if ( m_mode == Mode::Extend )
		{
			s += QStringLiteral( "  |  nová délka %1 m" ).arg( num( ( b - a ).norm() / m_scale ) );
		}
		else if ( m_mode == Mode::Offset )
		{
			CCVector2d sa;
			CCVector2d sb;
			if ( lineEnds( m_sel, sa, sb ) )
			{
				s += QStringLiteral( "  |  vzdálenost %1 m" ).arg( num( dist( closestOnSegment( a, b, sa ), sa ) / m_scale ) );
			}
		}
	}
	if ( !m_typed.isEmpty() )
	{
		s += QStringLiteral( "  |  zadáno: %1 (Enter)" ).arg( m_typed );
	}
	Q_EMIT statusChanged( s );
}

// ---------------------------------------------------------------- události

void DrawTool::benchFill()
{
	// ladění výkonu: QREZY_BENCH=N → N náhodných čar do aktuálního výkresu (prostřední klik)
	const int n = std::max( 1, qEnvironmentVariableIntValue( "QREZY_BENCH" ) );
	CCVector2d c;
	screenToLocal( m_mousePos, c );
	const double R = 15.0 * m_scale;
	UndoItem u;
	unsigned seed = 12345;
	auto rnd = [&seed]() { seed = seed * 1103515245u + 12345u; return ( ( seed >> 8 ) & 0xFFFF ) / 65535.0; };
	{
		PerfScope p2( "bench add lines" );
		for ( int i = 0; i < n; ++i )
		{
			const CCVector2d a = c + CCVector2d( ( rnd() - 0.5 ) * 2 * R, ( rnd() - 0.5 ) * 2 * R );
			const CCVector2d b = a + CCVector2d( ( rnd() - 0.5 ) * 2.0 * m_scale, ( rnd() - 0.5 ) * 2.0 * m_scale );
			addLine( a, b, Drawing::layerIdAt( i % 5 ), i % 4 == 0, &u ); // každá 4. zakrytá (čárkovaně)
		}
	}
	pushUndo( std::move( u ) );
	refreshLayer();
	updateLineVisibility();
	redraw2D();
}

bool DrawTool::eventFilter( QObject* obj, QEvent* event )
{
	if ( obj != m_winObject || !m_win )
	{
		return QObject::eventFilter( obj, event );
	}

	// měření plynulosti (F12): kolik trvá samotné překreslení okna (vykreslení se spustí tady, aby šlo změřit)
	if ( PerfStats::on() && !m_paintMeasuring && ( event->type() == QEvent::UpdateRequest || event->type() == QEvent::Paint ) )
	{
		m_paintMeasuring = true;
		{
			PerfScope perf_( "paint (vykreslení okna)" );
			obj->event( event );
		}
		m_paintMeasuring = false;
		return true;
	}

	switch ( event->type() )
	{
	case QEvent::MouseButtonPress:
	case QEvent::MouseButtonDblClick: // rychlé druhé kliknutí = další bod, ne dvojklik
	{
		PerfScope perf_( "mousePress" );
		auto* e = static_cast<QMouseEvent*>( event );
		m_mousePos = e->pos();
		if ( m_panning )
		{
			return true;
		}
		if ( e->button() == Qt::LeftButton && !( e->modifiers() & Qt::ShiftModifier ) )
		{
			if ( m_mode == Mode::Select && m_step == 0 )
			{
				ccPolyline* hp = nullptr;
				int he = 0;
				if ( !( e->modifiers() & Qt::ControlModifier ) && pickHandle( e->pos(), hp, he ) )
				{
					// úchop: konec vybrané čáry se přesune dalším klikem
					CCVector2d a;
					CCVector2d b;
					if ( !dimEnds( hp, a, b ) )
					{
						lineEnds( hp, a, b );
					}
					m_selEnd = he;
					m_fixed = ( he == 0 ) ? b : a;
					select( hp );
					m_step = 1;
					updateTip();
					updateStatus();
					redraw2D();
				}
				else
				{
					m_winPressed = true;
					m_winDragging = false;
					m_winStart = e->pos();
				}
			}
			else if ( m_mode == Mode::ExtendTo && m_step == 0 )
			{
				// prodloužit k čáře: výběr čar jako ve Výběru (klik přidá / odebere, okno)
				m_winPressed = true;
				m_winDragging = false;
				m_winStart = e->pos();
			}
			else if ( m_mode == Mode::RefCopy && !m_frame.plan )
			{
				// převzít z reference: výběr jako ve Výběru (klik, okno), Enter = zkopírovat
				m_winPressed = true;
				m_winDragging = false;
				m_winStart = e->pos();
			}
			else
			{
				onDataPoint( e->pos() );
			}
		}
		else if ( e->button() == Qt::LeftButton || e->button() == Qt::MiddleButton )
		{
			// Shift + levé tažení nebo tažení kolečkem = posun pohledu
			m_panning = true;
			m_panMoved = false;
			m_panButton = e->button();
			m_panPress = e->pos();
			m_panLast = e->pos();
		}
		else if ( e->button() == Qt::RightButton )
		{
			m_rightPressed = true;
		}
		return true; // CloudCompare tlačítka myši nedostane (žádné otáčení ani posun omylem)
	}
	case QEvent::MouseButtonRelease:
	{
		PerfScope perf_( "mouseRelease" );
		auto* e = static_cast<QMouseEvent*>( event );
		m_mousePos = e->pos();
		if ( m_panning && e->button() == m_panButton )
		{
			m_panning = false;
			if ( !m_panMoved )
			{
				if ( m_panButton == Qt::MiddleButton && qEnvironmentVariableIsSet( "QREZY_BENCH" ) )
				{
					benchFill();
				}
				else if ( m_panButton == Qt::MiddleButton )
				{
					// prostřední kliknutí = ukázat místo ve 3D
					CCVector2d P;
					if ( screenToLocal( e->pos(), P ) )
					{
						const CCVector3d P3 = m_frame.to3D( P, false );
						Q_EMIT show3DRequested( P3.x, P3.y, m_frame.plan ? std::numeric_limits<double>::quiet_NaN() : P3.z );
					}
				}
				else
				{
					onDataPoint( e->pos() ); // Shift + kliknutí = obyčejný bod
				}
			}
		}
		else if ( e->button() == Qt::LeftButton && m_winPressed && m_mode == Mode::RefCopy )
		{
			m_winPressed = false;
			const bool ctrl = ( e->modifiers() & Qt::ControlModifier );
			if ( m_winDragging )
			{
				m_winDragging = false;
				refWindow( m_winStart, e->pos(), ctrl );
			}
			else
			{
				ccPolyline* p = refPick( e->pos() );
				auto it = std::find( m_refSel.begin(), m_refSel.end(), p );
				if ( ctrl )
				{
					if ( p && it != m_refSel.end() )
						m_refSel.erase( it );
					else if ( p )
						m_refSel.push_back( p );
				}
				else
				{
					m_refSel.clear();
					if ( p )
						m_refSel.push_back( p );
				}
			}
			m_flash = QStringLiteral( "Vybráno z reference: %1 – Enter = zkopírovat, pravé = zrušit výběr" ).arg( m_refSel.size() );
			refreshLayer();
			updateTip();
			updateStatus();
			redraw2D();
			return true;
		}
		else if ( e->button() == Qt::LeftButton && m_winPressed )
		{
			m_winPressed = false;
			const bool ctrl = ( e->modifiers() & Qt::ControlModifier ) || m_mode == Mode::ExtendTo; // prodloužit k čáře: výběr se vždy přidává
			if ( m_winDragging )
			{
				m_winDragging = false;
				selectWindow( m_winStart, e->pos(), ctrl );
			}
			else
			{
				ccPolyline* p = pickLine( e->pos() );
				m_cycle.clear();
				m_cycleIdx = 0;
				if ( ctrl )
				{
					if ( p )
						toggleSelected( p );
				}
				else
				{
					setSelection( p ? std::vector<ccPolyline*>{ p } : std::vector<ccPolyline*>{} );
					// prvky na sobě: pravé tlačítko pak přepíná mezi prvky v okolí kliku (jako MicroStation)
					if ( p )
					{
						m_cycle = pickAll( e->pos() );
						auto it = std::find( m_cycle.begin(), m_cycle.end(), p );
						if ( it != m_cycle.end() )
						{
							std::rotate( m_cycle.begin(), it, it + 1 ); // vybraný první
						}
						if ( m_cycle.size() > 1 )
						{
							m_flash = QStringLiteral( "Prvek 1/%1 – pravé tlačítko = další prvek v místě kliku" ).arg( m_cycle.size() );
						}
						else
						{
							m_cycle.clear();
						}
					}
				}
			}
			updateStatus();
		}
		else if ( e->button() == Qt::RightButton && m_rightPressed )
		{
			// pravé tlačítko = vždy jen reset (konec čáry / zpět o krok nástroje)
			m_rightPressed = false;
			// popis místnosti za myší: pravé = přepnout na odkazovou čáru (kroužek, lom, popis) – když se popis do místnosti nevejde;
			// s odkazovou čarou pravé = zpět o krok, u kroužku zpět na popis za myší
			if ( m_mode == Mode::RoomLabel && m_roomPlacing )
			{
				if ( !m_roomLab.leader )
				{
					m_roomLab.leader = true;
					m_step = 0;
					m_flash = QStringLiteral( "Popis s odkazovou čarou: klikněte kroužek v místnosti, lom a popis (pravé = zpět)" );
				}
				else if ( m_step > 0 )
				{
					--m_step;
					m_flash = QStringLiteral( "Odkazová čára: zpět o krok" );
				}
				else
				{
					m_roomLab.leader = false;
					m_flash = QStringLiteral( "Popis za myší (pravé = s odkazovou čarou)" );
				}
				updateStatus();
				keepCrossCursor();
				updateTip();
				redraw2D();
				return true;
			}
			// pomocný řez pro popis místnosti / okno: pravé = zpět o krok, u 1. bodu bez řezu (návrat do nástroje)
			if ( m_mode == Mode::SectionDef && m_secReturn != 0 )
			{
				if ( m_step > 0 )
				{
					--m_step;
					m_flash = QStringLiteral( "Pomocný řez: zpět o krok" );
					updateStatus();
					keepCrossCursor();
					updateTip();
					redraw2D();
				}
				else
				{
					m_flash = QStringLiteral( "Pomocný řez zrušen – prvek dál čeká na výšku (C = nový pomocný řez, pravé = ukončit)" );
					finishSecReturn( false );
				}
				return true;
			}
			// výběr: prvky na sobě – pravé přepne na další prvek v místě kliku, po posledním výběr zruší
			if ( m_mode == Mode::Select && m_step == 0 && m_cycle.size() > 1 && m_selSet.size() == 1 && m_cycleIdx < m_cycle.size() && m_selSet.front() == m_cycle[m_cycleIdx] )
			{
				++m_cycleIdx;
				if ( m_cycleIdx < m_cycle.size() && lineExists( m_cycle[m_cycleIdx] ) )
				{
					setSelection( { m_cycle[m_cycleIdx] } );
					m_flash = QStringLiteral( "Prvek %1/%2 – pravé tlačítko = další prvek" ).arg( m_cycleIdx + 1 ).arg( m_cycle.size() );
				}
				else
				{
					setSelection( {} );
					m_cycle.clear();
					m_flash = QStringLiteral( "Výběr zrušen" );
				}
				updateStatus();
				keepCrossCursor();
				updateTip();
				redraw2D();
				return true;
			}
			m_cycle.clear();
			// prodloužit k čáře: pravé při výběru = hotovo → cílová čára; pravé u cílové = zpět k výběru (výběr zůstane)
			if ( m_mode == Mode::ExtendTo && ( m_step == 1 || !m_selSet.empty() ) )
			{
				m_step = m_step == 0 ? 1 : 0;
				updateStatus();
				keepCrossCursor();
				updateTip();
				redraw2D();
				return true;
			}
			// délková kóta s ručním textem: pravé při čekání na text = text automaticky
			if ( m_mode == Mode::Dim && m_dimWaitText )
			{
				UndoItem u;
				addDimUV( m_dimPrevA, m_dimPrevB, m_dimL, m_dimDir, std::numeric_limits<double>::quiet_NaN(), &u );
				pushUndo( std::move( u ) );
				m_dimWaitText = false;
				refreshLayer();
			}
			// převzít z reference: pravé = zrušit výběr
			if ( m_mode == Mode::RefCopy && !m_refSel.empty() )
			{
				m_refSel.clear();
				m_flash = QStringLiteral( "Výběr z reference zrušen" );
				refreshLayer();
				updateStatus();
				keepCrossCursor();
				updateTip();
				redraw2D();
				return true;
			}
			// popis místnosti: pravé = zpět o poslední bod obrysu
			if ( m_mode == Mode::RoomLabel && !m_roomPlacing && !m_roomPolyDone && !m_roomPoly.empty() )
			{
				m_roomPoly.pop_back();
				m_step = static_cast<int>( m_roomPoly.size() );
				m_flash = m_roomPoly.empty() ? QStringLiteral( "Obrys místnosti zrušen" ) : QStringLiteral( "Poslední bod obrysu zrušen" );
				updateStatus();
				keepCrossCursor();
				updateTip();
				redraw2D();
				return true;
			}
			// okno / dveře čekají na výšku: pravé = ukončit (další pravé už jako obvykle)
			if ( m_doorPend && m_step == 0 && ( m_mode == Mode::Opening || m_mode == Mode::Door || ( m_mode == Mode::RoomLabel && !m_roomPlacing && ( m_roomPoly.empty() || m_roomPolyDone ) ) ) )
			{
				m_doorPend = false;
				m_doorHeightTx = nullptr;
				if ( m_mode == Mode::RoomLabel )
				{
					m_roomPoly.clear();
					m_roomPolyDone = false;
				}
				m_flash = m_doorKind == 1 ? QStringLiteral( "Okno ukončeno" ) : m_doorKind == 0 ? QStringLiteral( "Dveře ukončeny" ) : QStringLiteral( "Místnost ukončena" );
				updateStatus();
				keepCrossCursor();
				updateTip();
				redraw2D();
				return true;
			}
			// nástroj nic nedělá → pravé zruší stopu pomocného řezu (čára + šipky)
			const bool idle = m_step == 0 && m_chain.empty() && m_arcPts.empty() && !m_clHas && m_clBatch.empty() && m_selSet.empty() && !m_sel;
			if ( idle && m_auxKeep )
			{
				m_auxKeep = false;
			}
			if ( m_mode == Mode::Select && m_step == 0 )
			{
				setSelection( {} );
			}
			if ( ( m_mode == Mode::Move || m_mode == Mode::Copy ) && !m_selSet.empty() )
			{
				setSelection( {} ); // reset zruší výběr, další klik vybírá čáru
			}
			m_chain.clear();
			m_arcPts.clear();
			m_arcSweep = 0.0;
			m_perpLock = false;
			m_clHas = false; // čára z mračna: reset = zahodit náhled
			m_clJoins.clear();
			if ( ( m_mode == Mode::CloudBatch || m_mode == Mode::CloudRoom ) && !m_clBatch.empty() )
			{
				skipBatchPhase(); // hromadně / místnost: pravé = přeskočit jen aktuální fázi
			}
			else
			{
				m_clBatch.clear();
			}
			m_step = 0;
			select( nullptr );
			m_typed.clear();
			updateStatus();
		}
		keepCrossCursor();
		updateTip();
		redraw2D();
		return true;
	}
	case QEvent::MouseMove:
	{
		PerfScope perf_( "mouseMove" );
		struct SegCacheScope
		{
			const DrawTool* t;
			explicit SegCacheScope( const DrawTool* d ) : t( d ) { t->m_segCacheOn = true; t->m_segCacheValid = false; }
			~SegCacheScope() { t->m_segCacheOn = false; t->m_segCacheValid = false; t->m_segCache.clear(); }
		} segScope( this );
		auto* e = static_cast<QMouseEvent*>( event );
		m_mousePos = e->pos();
		if ( m_probeOn )
		{
			m_probeHas = false;
			m_probeTimer->start();
		}
		if ( m_panning )
		{
			const int tol = ( m_panButton == Qt::MiddleButton ) ? 3 * ClickTolerance : ClickTolerance;
			if ( !m_panMoved && ( e->pos() - m_panPress ).manhattanLength() > tol )
			{
				m_panMoved = true;
			}
			if ( m_panMoved )
			{
				panBy( e->pos() - m_panLast );
				m_panLast = e->pos();
			}
			updateTip();
			redraw2D();
			return true;
		}
		if ( m_winPressed && ( e->buttons() & Qt::LeftButton ) && !m_winDragging && ( e->pos() - m_winStart ).manhattanLength() > ClickTolerance )
		{
			m_winDragging = true;
		}
		SnapType st;
		const CCVector2d* from = nullptr;
		if ( m_mode == Mode::Line && !m_chain.empty() )
		{
			from = &m_chain.back();
		}
		else if ( ( ( m_mode == Mode::Move || m_mode == Mode::Copy ) && m_step == 2 ) || ( ( m_mode == Mode::SectionDef || m_mode == Mode::RotateView ) && m_step == 1 ) )
		{
			from = &m_base;
		}
		else if ( m_mode == Mode::Measure && m_step == 1 && !m_measDone )
		{
			from = &m_measA;
		}
		else if ( m_mode == Mode::Dim && ( m_step == 1 || ( m_step == 3 && !m_dimWaitText ) ) )
		{
			from = &m_dimA; // pomocné čáry (svisle / vodorovně) a Ortho od posledního bodu kóty
		}
		else if ( ( m_mode == Mode::Modify || m_mode == Mode::Select ) && m_step == 1 )
		{
			from = &m_fixed;
		}
		else if ( m_mode == Mode::InsertVertex && m_step == 1 )
		{
			from = &m_fixed;
		}
		else if ( m_mode == Mode::Arc && !m_arcPts.empty() )
		{
			from = &m_arcPts.back();
		}
		m_trackLines.clear();
		m_cursor = cursorPoint( e->pos(), st, from, &m_trackLines );
		if ( m_mode == Mode::Arc && m_arcMethod == 2 && m_arcPts.size() == 2 && dist( m_cursor, m_arcPts[1] ) > 1e-9 )
		{
			// směr oblouku podle pohybu myši kolem středu
			const double ang = std::atan2( m_cursor.y - m_arcPts[1].y, m_cursor.x - m_arcPts[1].x );
			m_arcSweep += wrapPi( ang - m_arcPrevAng );
			m_arcSweep = std::max( -TwoPi + 1e-3, std::min( TwoPi - 1e-3, m_arcSweep ) );
			m_arcPrevAng = ang;
		}
		m_cursorSnap = st;
		m_hasCursor = true;

		// trasování: vzdálenost se zadává od získaného bodu (ne od posledního bodu čáry)
		m_cursorTracked = false;
		for ( const auto& tl : m_trackLines )
		{
			if ( !from || ( tl.first - *from ).norm() > 1e-9 )
			{
				m_cursorTracked = true;
				m_trackFrom = tl.first;
				break;
			}
		}
		// kandidát na získání bodu (stojí-li kurzor na konci/středu/průsečíku)
		// … nebo kdekoli na vodicí čáře reference (malý pohyb po ní čekání nezruší)
		// trasování nezávisí na nastavení přichytávání: kandidáta na získání bodu hledat ve všem
		SnapType tst = st;
		CCVector2d tP = m_cursor;
		if ( m_trackingOn && ( !m_snapOn || m_snapMask != SnapAll ) && !m_perpRefValid )
		{
			tP = snapPointMasked( e->pos(), tst, SnapAll, true );
		}
		const bool onG = ( tst == SnapType::OnLine && onGuide( tP ) );
		const bool candOk = m_perpRefValid || tst == SnapType::End || tst == SnapType::Mid || tst == SnapType::Intersection || onG;
		m_lastCand = m_perpRefValid ? m_perpRef : tP;
		const double candTol = onG ? 3.0 * pixelSize() : 1e-9;
		if ( m_trackingOn && candOk )
		{
			if ( m_hoverValid && onG && ( m_hoverCand - m_lastCand ).norm() <= candTol )
			{
				m_lastCand = m_hoverCand; // stále stejný kandidát
			}
			if ( !m_hoverValid || ( m_hoverCand - m_lastCand ).norm() > 1e-9 )
			{
				m_hoverCand = m_lastCand;
				m_hoverValid = true;
				m_hoverTimer->start();
			}
		}
		else
		{
			m_hoverValid = false;
			m_hoverTimer->stop();
		}
		keepCrossCursor();
		updateTip();
		updateStatus();
		// pohyb myši mění jen kurzor a náhled (updateTip) – vrstvu kresby (texty, kóty, reference) znovu nesestavovat
		redrawOverlay();
		if ( e->buttons() != Qt::NoButton )
		{
			return true; // tažení tlačítkem nepouštět do CloudCompare
		}
		break;
	}
	case QEvent::Enter:
		if ( QWidget* w = qobject_cast<QWidget*>( m_winObject ) )
		{
			w->setFocus();
		}
		keepCrossCursor();
		break;
	case QEvent::Leave:
		m_hasCursor = false;
		updateTip();
		redraw2D();
		break;
	case QEvent::Wheel:
	{
		auto* e = static_cast<QWheelEvent*>( event );
		if ( e->modifiers() & Qt::ControlModifier )
		{
			// Ctrl + kolečko = tloušťka řezu
			const int d = e->angleDelta().y();
			if ( d != 0 )
			{
				Q_EMIT thicknessWheel( d > 0 ? 1 : -1 );
			}
			return true;
		}
		// zoom k místu pod kurzorem
		const int d = e->angleDelta().y();
		if ( d != 0 && !( e->modifiers() & ( Qt::ShiftModifier | Qt::AltModifier ) ) )
		{
			zoomAtCursor( m_win, e->position().toPoint(), d / 8.0f );
			updateTip();
			redraw2D();
			return true;
		}
		QTimer::singleShot( 0, this, [this]() { updateTip(); redraw2D(); } );
		break;
	}
	case QEvent::ShortcutOverride:
	case QEvent::KeyPress:
	{
		auto* e = static_cast<QKeyEvent*>( event );
		const int k = e->key();

		const bool ctrl = ( e->modifiers() & Qt::ControlModifier );
		// horní řada bez Shiftu = menu nástrojů (jako MicroStation), čísla z numerické klávesnice nebo se Shiftem
		const int rowDigit = topRowDigit( e );
		const bool digit = rowDigit < 0 && ( ( k >= Qt::Key_0 && k <= Qt::Key_9 ) || k == Qt::Key_Comma || k == Qt::Key_Period );
		const bool plain = !ctrl && !( e->modifiers() & ( Qt::AltModifier | Qt::ShiftModifier ) );
		const bool wantsNumber = ( m_mode == Mode::Line && ( !m_chain.empty() || m_cursorTracked ) ) || ( ( m_mode == Mode::Move || m_mode == Mode::Copy ) && m_step == 2 )
		                      || ( ( m_mode == Mode::Modify || m_mode == Mode::Select ) && m_step == 1 )
		                      || ( ( m_mode == Mode::Offset || m_mode == Mode::Extend ) && m_step == 1 );

		bool handled = true;
		if ( digit && wantsNumber )
		{
			if ( event->type() == QEvent::KeyPress )
			{
				m_typed += ( k == Qt::Key_Comma || k == Qt::Key_Period ) ? QStringLiteral( "," ) : e->text();
				updateStatus();
			}
		}
		else if ( k == Qt::Key_Backspace && !m_typed.isEmpty() )
		{
			if ( event->type() == QEvent::KeyPress )
			{
				m_typed.chop( 1 );
				updateStatus();
			}
		}
		else if ( ( k == Qt::Key_Return || k == Qt::Key_Enter ) && !m_typed.isEmpty() )
		{
			if ( event->type() == QEvent::KeyPress )
			{
				bool ok = false;
				const double v = QString( m_typed ).replace( ',', '.' ).toDouble( &ok );
				m_typed.clear();
				if ( ok )
				{
					onTypedValue( v );
				}
				updateTip();
				updateStatus();
				redraw2D();
			}
		}
		else if ( ( k == Qt::Key_Return || k == Qt::Key_Enter ) && m_typed.isEmpty() && m_mode == Mode::ExtendTo && m_step == 0 && !m_selSet.empty() )
		{
			if ( event->type() == QEvent::KeyPress )
			{
				m_step = 1;
				updateStatus();
				updateTip();
				redraw2D();
			}
		}
		else if ( ( k == Qt::Key_Return || k == Qt::Key_Enter ) && m_typed.isEmpty() && m_mode == Mode::RefCopy )
		{
			if ( event->type() == QEvent::KeyPress )
			{
				copyRefSelection(); // Enter = zkopírovat výběr z reference
				updateTip();
				updateStatus();
			}
		}
		else if ( plain && ( k == Qt::Key_N || k == Qt::Key_M ) && !m_frame.plan )
		{
			if ( event->type() == QEvent::KeyPress && !e->isAutoRepeat() )
			{
				Q_EMIT guideKey( k == Qt::Key_N ? 0 : 1 ); // N = svislé vodicí z půdorysu, M = vodorovné z reference
			}
		}
		else if ( ( k == Qt::Key_Return || k == Qt::Key_Enter ) && m_typed.isEmpty() && m_mode == Mode::SectionDef && m_secReturn != 0 && m_step == 0 )
		{
			if ( event->type() == QEvent::KeyPress )
			{
				// Enter = automatický pomocný řez (okno kolmo přes střed, místnost přes těžiště)
				emitAuxSection( m_secAutoA, m_secAutoB, m_secAutoS );
				finishSecReturn( true );
			}
		}
		else if ( ( k == Qt::Key_Return || k == Qt::Key_Enter ) && m_typed.isEmpty() && m_mode == Mode::RoomLabel && !m_roomPlacing && !m_roomPolyDone && m_roomPoly.size() >= 3 )
		{
			if ( event->type() == QEvent::KeyPress )
			{
				finishRoomPoly(); // Enter = uzavřít obrys místnosti
				updateTip();
				updateStatus();
				redraw2D();
			}
		}
		else if ( ( k == Qt::Key_Return || k == Qt::Key_Enter ) && m_typed.isEmpty() && ( m_mode == Mode::CloudRoom || m_mode == Mode::CloudBatch ) )
		{
			if ( event->type() == QEvent::KeyPress )
			{
				acceptBatch(); // Enter = potvrdit místnost / hromadné čáry
				updateTip();
				updateStatus();
				redraw2D();
			}
		}
		else if ( ( k == Qt::Key_Return || k == Qt::Key_Enter ) && m_typed.isEmpty() && ( m_mode == Mode::Line || m_mode == Mode::CloudLine ) )
		{
			if ( event->type() == QEvent::KeyPress )
			{
				if ( m_mode == Mode::CloudLine )
				{
					acceptCloudLine(); // Enter = potvrdit čáru z mračna
				}
				else if ( m_chain.size() >= 2 )
				{
					// Enter = další úsek kolmo na předchozí (jen jeden úsek; znovu Enter = zrušit)
					CCVector2d d = m_chain.back() - m_chain[m_chain.size() - 2];
					if ( d.norm() > 1e-9 && !m_perpLock )
					{
						d.normalize();
						m_perpDir = CCVector2d( -d.y, d.x );
						m_perpLock = true;
					}
					else
					{
						m_perpLock = false;
					}
				}
				else
				{
					m_flash = QStringLiteral( "Kolmo: nejdřív nakreslete úsek, pak Enter = další úsek kolmo na něj" );
				}
				updateTip();
				updateStatus();
				redraw3D();
			}
		}
		else if ( k == Qt::Key_Escape )
		{
			if ( event->type() == QEvent::KeyPress )
			{
				// Esc = zrušit krok; bez rozdělané práce zpět na Výběr (jako ve Vrstevnicích)
				if ( m_mode == Mode::SectionDef && m_secReturn != 0 )
				{
					m_flash = QStringLiteral( "Pomocný řez zrušen – prvek dál čeká na výšku (C = nový pomocný řez, pravé = ukončit)" );
					finishSecReturn( false );
				}
				else if ( m_mode == Mode::Select && m_step == 0 )
				{
					setSelection( {} );
					updateStatus();
				}
				else if ( m_step == 0 && m_chain.empty() && m_arcPts.empty() && !m_clHas )
				{
					setMode( Mode::Select );
				}
				else
				{
					resetTool();
				}
			}
		}
		else if ( k == Qt::Key_Z && ctrl )
		{
			if ( event->type() == QEvent::KeyPress )
				undo();
		}
		else if ( k >= Qt::Key_F1 && k <= Qt::Key_F7 && !ctrl )
		{
			if ( event->type() == QEvent::KeyPress )
			{
				const int id = Drawing::layerIdForKey( k - Qt::Key_F1 );
				if ( id >= 0 )
					setCategory( id );
			}
		}
		else if ( plain && k == Qt::Key_Z )
		{
			if ( event->type() == QEvent::KeyPress && !e->isAutoRepeat() )
				setHidden( !m_hidden ); // Z = zakrytá čára
		}
		else if ( k == Qt::Key_F9 && !ctrl )
		{
			if ( event->type() == QEvent::KeyPress && !e->isAutoRepeat() )
				setSnapOn( !m_snapOn ); // F9 = přichytávání zap / vyp
		}
		else if ( plain && k == Qt::Key_W )
		{
			if ( event->type() == QEvent::KeyPress && !e->isAutoRepeat() )
			{
				setSnapMask( m_snapMask ^ SnapOnLine ); // W = přichytávání na čáru zap / vyp
				m_flash = ( m_snapMask & SnapOnLine ) ? QStringLiteral( "Přichytávání na čáru ZAPNUTO (W)" ) : QStringLiteral( "Přichytávání na čáru VYPNUTO (W)" );
				updateStatus();
			}
		}
		else if ( k == Qt::Key_F8 && !ctrl )
		{
			if ( event->type() == QEvent::KeyPress )
				setOrtho( !m_ortho );
		}
		else if ( k == Qt::Key_F12 && ctrl && ( static_cast<QKeyEvent*>( event )->modifiers() & Qt::ShiftModifier ) )
		{
			if ( event->type() == QEvent::KeyPress && !static_cast<QKeyEvent*>( event )->isAutoRepeat() )
			{
				Q_EMIT diagRequested(); // Ctrl+Shift+F12 = výpis oken (diagnostika)
			}
		}
		else if ( k == Qt::Key_F12 && ctrl )
		{
			if ( event->type() == QEvent::KeyPress && !static_cast<QKeyEvent*>( event )->isAutoRepeat() )
			{
				setLineLayer( !m_lineLayerOn ); // Ctrl+F12 = rychlé kreslení čar zap / vyp
			}
		}
		else if ( k == Qt::Key_F12 && !ctrl )
		{
			if ( event->type() == QEvent::KeyPress && !static_cast<QKeyEvent*>( event )->isAutoRepeat() )
			{
				if ( static_cast<QKeyEvent*>( event )->modifiers() & Qt::ShiftModifier )
				{
					// Shift+F12: vrstvu popisků ukládat do obrázku okna ano / ne (kdyby to grafika nezvládala)
					RezLayer::cacheEnabled() = !RezLayer::cacheEnabled();
					m_flash = RezLayer::cacheEnabled() ? QStringLiteral( "Popisky: rychlé kreslení z obrázku okna ZAPNUTO (Shift+F12)" )
					                                   : QStringLiteral( "Popisky: rychlé kreslení z obrázku okna VYPNUTO (Shift+F12)" );
					updateStatus();
					redraw2D();
				}
				else
				{
					togglePerfMeasure();
				}
			}
		}
		else if ( k == Qt::Key_F11 && !ctrl )
		{
			if ( event->type() == QEvent::KeyPress )
				setTracking( !m_trackingOn );
		}
		else if ( k == Qt::Key_Delete )
		{
			if ( event->type() == QEvent::KeyPress )
				setMode( Mode::Delete );
		}
		else if ( rowDigit == 3 || rowDigit == 7 )
		{
			if ( event->type() == QEvent::KeyPress )
			{
				const int g = rowDigit;
				QTimer::singleShot( 0, this, [this, g]() { showToolMenu( g ); } );
			}
		}
		else if ( rowDigit == 8 )
		{
			if ( event->type() == QEvent::KeyPress )
				setMode( Mode::Delete );
		}
		else if ( rowDigit == 1 )
		{
			if ( event->type() == QEvent::KeyPress )
				setMode( Mode::Select );
		}
		else if ( k == Qt::Key_A && ctrl )
		{
			if ( event->type() == QEvent::KeyPress )
				selectAll();
		}
		else if ( plain && k == Qt::Key_Q )
		{
			if ( event->type() == QEvent::KeyPress )
				setMode( Mode::Line );
		}
		else if ( plain && k == Qt::Key_V )
		{
			if ( event->type() == QEvent::KeyPress )
				setMode( Mode::CloudLine );
		}
		else if ( plain && k == Qt::Key_C )
		{
			if ( event->type() == QEvent::KeyPress )
			{
				if ( m_doorPend && m_frame.plan && ( m_mode == Mode::Opening || m_mode == Mode::Door || ( m_mode == Mode::RoomLabel && !m_roomPlacing ) ) )
				{
					// okno / dveře / místnost čekají na výšku → nový pomocný řez pro tentýž prvek
					startSecPick( m_doorKind == 2 ? 2 : ( m_doorKind == 1 ? 1 : 3 ), m_secAutoA, m_secAutoB, m_secAutoS );
				}
				else
				{
					QTimer::singleShot( 0, this, [this]() { Q_EMIT auxSectionRequested(); } );
				}
			}
		}
		else if ( plain && k == Qt::Key_A )
		{
			if ( event->type() == QEvent::KeyPress )
				QTimer::singleShot( 0, this, [this]() { showToolMenu( Qt::Key_A ); } );
		}
		else if ( plain && k == Qt::Key_D )
		{
			if ( event->type() == QEvent::KeyPress )
				setMode( Mode::Measure );
		}
		else if ( plain && k == Qt::Key_E )
		{
			if ( event->type() == QEvent::KeyPress )
				setMode( Mode::Arc );
		}
		else if ( plain && k == Qt::Key_F )
		{
			if ( event->type() == QEvent::KeyPress )
				setMode( Mode::Opening );
		}
		else if ( plain && k == Qt::Key_G )
		{
			if ( event->type() == QEvent::KeyPress )
				setMode( Mode::Door );
		}
		else if ( plain && k == Qt::Key_B )
		{
			if ( event->type() == QEvent::KeyPress && !static_cast<QKeyEvent*>( event )->isAutoRepeat() )
			{
				Q_EMIT showPointsKey(); // B = změřené body zobrazit / skrýt
			}
		}
		else if ( plain && k == Qt::Key_H )
		{
			if ( event->type() == QEvent::KeyPress )
				setMode( Mode::RoomLabel );
		}
		else if ( plain && k == Qt::Key_J )
		{
			// J = délková kóta, další J = výšková (kačena) a zpět
			if ( event->type() == QEvent::KeyPress )
				setMode( m_mode == Mode::Dim ? Mode::Kota : Mode::Dim );
		}
		else
		{
			handled = false;
		}

		if ( handled )
		{
			e->accept();
			return true;
		}
		break;
	}
	default:
		break;
	}
	return QObject::eventFilter( obj, event );
}


// ---------------------------------------------------------------- výběr

bool DrawTool::lineAttrs( ccPolyline* poly, int& cat, bool& hidden ) const
{
	if ( !poly )
	{
		return false;
	}
	cat = poly->hasMetaData( Drawing::MetaCategory ) ? poly->getMetaData( Drawing::MetaCategory ).toInt() : m_category;
	hidden = poly->hasMetaData( Drawing::MetaHidden ) && poly->getMetaData( Drawing::MetaHidden ).toBool();
	return poly->hasMetaData( Drawing::MetaCategory );
}

bool DrawTool::isSelected( ccPolyline* poly ) const
{
	return poly && std::find( m_selSet.begin(), m_selSet.end(), poly ) != m_selSet.end();
}

void DrawTool::restoreLook( ccPolyline* poly )
{
	if ( !poly )
	{
		return;
	}
	if ( poly == m_sel )
	{
		poly->setColor( ccColor::Rgb( 255, 220, 0 ) );
		poly->setWidth( 4 );
	}
	else if ( isSelected( poly ) )
	{
		poly->setColor( ccColor::Rgb( 60, 180, 255 ) ); // vybraná čára
		poly->setWidth( 3 );
	}
	else if ( isText( poly ) )
	{
		poly->setColor( ccColor::Rgb( 255, 235, 140 ) );
		poly->setWidth( 1 );
	}
	else
	{
		int cat;
		bool hid;
		lineAttrs( poly, cat, hid );
		poly->setColor( toRgb( Drawing::displayColor( cat, hid ) ) );
		poly->setWidth( 2 );
	}
	poly->prepareDisplayForRefresh();
}

void DrawTool::applyLook( ccPolyline* poly, int cat, bool hidden )
{
	if ( !poly || isText( poly ) )
	{
		return;
	}
	poly->setMetaData( Drawing::MetaCategory, cat );
	poly->setMetaData( Drawing::MetaHidden, hidden );
	poly->setName( Drawing::categoryName( cat ) + ( isArc( poly ) ? QStringLiteral( " – oblouk" ) : QString() ) + ( hidden ? QStringLiteral( " (zakrytá)" ) : QString() ) );
	if ( auto* rl = dynamic_cast<RezLine*>( poly ) )
	{
		rl->setDashed( hidden );
	}
	restoreLook( poly );
}

void DrawTool::pruneSelection()
{
	std::vector<ccPolyline*> keep;
	for ( ccPolyline* p : m_selSet )
	{
		if ( lineExists( p ) )
		{
			keep.push_back( p );
		}
	}
	m_selSet.swap( keep );
}

void DrawTool::setSelection( const std::vector<ccPolyline*>& selIn )
{
	// popis místnosti: vybraná část = celý popis (rámeček, dělicí čára, texty, odkazová čára)
	std::vector<ccPolyline*> sel = selIn;
	{
		std::vector<int> ids;
		for ( ccPolyline* p : selIn )
		{
			const int id = p ? p->getMetaData( "qRezy.roomLabelId" ).toInt() : 0;
			if ( id > 0 && std::find( ids.begin(), ids.end(), id ) == ids.end() )
			{
				ids.push_back( id );
			}
		}
		for ( int id : ids )
		{
			for ( ccPolyline* q : roomLabelParts( id ) )
			{
				if ( std::find( sel.begin(), sel.end(), q ) == sel.end() )
				{
					sel.push_back( q );
				}
			}
		}
	}
	std::vector<ccPolyline*> old;
	old.swap( m_selSet );
	m_selSet = sel;
	for ( ccPolyline* p : old )
	{
		if ( lineExists( p ) )
		{
			restoreLook( p );
		}
	}
	for ( ccPolyline* p : m_selSet )
	{
		restoreLook( p );
	}
	redraw3D();
	updateTip();
}

void DrawTool::toggleSelected( ccPolyline* poly )
{
	std::vector<ccPolyline*> sel = m_selSet;
	auto it = std::find( sel.begin(), sel.end(), poly );
	if ( it != sel.end() )
	{
		sel.erase( it );
	}
	else
	{
		sel.push_back( poly );
	}
	setSelection( sel );
}

void DrawTool::selectAll()
{
	std::vector<ccPolyline*> sel;
	for ( const Segment& s : collectSegments() )
	{
		if ( !s.ref && std::find( sel.begin(), sel.end(), s.poly ) == sel.end() )
		{
			sel.push_back( s.poly );
		}
	}
	if ( m_mode != Mode::Select && m_mode != Mode::Move && m_mode != Mode::Copy )
	{
		m_mode = Mode::Select;
		resetTool();
		Q_EMIT modeChanged( m_mode );
	}
	setSelection( sel );
	updateStatus();
}

void DrawTool::deleteSelection()
{
	pruneSelection();
	if ( m_selSet.empty() )
	{
		return;
	}
	std::vector<ccPolyline*> sel = m_selSet;
	setSelection( {} );
	UndoItem u;
	for ( ccPolyline* p : sel )
	{
		removeLine( p, &u );
	}
	pushUndo( std::move( u ) );
	redraw3D();
	updateTip();
	updateStatus();
}

void DrawTool::selectWindow( const QPoint& p0, const QPoint& p1, bool add )
{
	CCVector2d a;
	CCVector2d b;
	CCVector2d c;
	CCVector2d d;
	// rohy okna v rovině kresby (pohled může být natočený)
	if ( !screenToLocal( p0, a ) || !screenToLocal( QPoint( p1.x(), p0.y() ), b ) || !screenToLocal( p1, c ) || !screenToLocal( QPoint( p0.x(), p1.y() ), d ) )
	{
		return;
	}
	const bool inside = p1.x() >= p0.x(); // zleva = jen uvnitř, zprava = i křížem
	const CCVector2d poly[4] = { a, b, c, d };
	auto pointIn = [&poly]( const CCVector2d& P ) -> bool
	{
		// konvexní čtyřúhelník: znaménko vektorových součinů
		int pos = 0;
		int neg = 0;
		for ( int i = 0; i < 4; ++i )
		{
			const CCVector2d& A = poly[i];
			const CCVector2d& B = poly[( i + 1 ) % 4];
			const double cr = ( B.x - A.x ) * ( P.y - A.y ) - ( B.y - A.y ) * ( P.x - A.x );
			if ( cr > 0 )
				++pos;
			else if ( cr < 0 )
				++neg;
		}
		return pos == 0 || neg == 0;
	};
	std::vector<ccPolyline*> sel = add ? m_selSet : std::vector<ccPolyline*>();
	// po prvcích: uvnitř = všechny úseky uvnitř, křížem = kterýkoli úsek zasažen
	std::vector<ccPolyline*> order;
	std::vector<std::pair<bool, bool>> state; //!< (všechny uvnitř, něco zasaženo)
	for ( const Segment& s : collectSegments() )
	{
		if ( s.ref || std::find( sel.begin(), sel.end(), s.poly ) != sel.end() )
		{
			continue;
		}
		size_t idx = std::find( order.begin(), order.end(), s.poly ) - order.begin();
		if ( idx == order.size() )
		{
			order.push_back( s.poly );
			state.push_back( { true, false } );
		}
		// text / kóta: celý obrys písmen / značky (ne jen počátek), aby šly vybrat oknem jako čáry
		std::vector<std::pair<CCVector2d, CCVector2d>> parts;
		if ( s.poly && isSymbol( s.poly ) )
		{
			const KotaGeom g = symGeom( s.poly );
			for ( size_t k = 0; k + 1 < g.segs.size(); k += 2 )
			{
				parts.emplace_back( m_frame.toUV( g.segs[k] ), m_frame.toUV( g.segs[k + 1] ) );
			}
		}
		else if ( s.poly && isText( s.poly ) )
		{
			const std::array<CCVector2d, 4> c = textCorners( s.poly, s.a );
			for ( int i = 0; i < 4; ++i )
			{
				parts.emplace_back( c[i], c[( i + 1 ) % 4] );
			}
		}
		if ( parts.empty() )
		{
			parts.emplace_back( s.a, s.b );
		}
		bool allIn = true;
		bool hit = false;
		for ( const auto& pr : parts )
		{
			const bool ia = pointIn( pr.first );
			const bool ib = pointIn( pr.second );
			allIn = allIn && ia && ib;
			hit = hit || ia || ib;
			for ( int i = 0; i < 4 && !hit; ++i )
			{
				CCVector2d I;
				hit = segmentIntersection( pr.first, pr.second, poly[i], poly[( i + 1 ) % 4], I );
			}
		}
		state[idx].first = state[idx].first && allIn;
		state[idx].second = state[idx].second || hit;
	}
	for ( size_t i = 0; i < order.size(); ++i )
	{
		if ( inside ? state[i].first : state[i].second )
		{
			sel.push_back( order[i] );
		}
	}
	setSelection( sel );
}

bool DrawTool::pickHandle( const QPoint& pos, ccPolyline*& poly, int& end ) const
{
	CCVector2d P;
	if ( m_selSet.empty() || !screenToLocal( pos, P ) )
	{
		return false;
	}
	const double tol = 6.0 * pixelSize();
	double best = tol;
	bool found = false;
	for ( ccPolyline* p : m_selSet )
	{
		CCVector2d a;
		CCVector2d b;
		if ( isDim( p ) )
		{
			dimEnds( p, a, b );
		}
		else if ( !lineEnds( p, a, b ) )
		{
			continue;
		}
		const double da = dist( a, P );
		const double db = dist( b, P );
		if ( da < best )
		{
			best = da;
			poly = p;
			end = 0;
			found = true;
		}
		if ( db < best )
		{
			best = db;
			poly = p;
			end = 1;
			found = true;
		}
	}
	return found;
}

// ---------------------------------------------------------------- body a texty

bool DrawTool::isText( const ccHObject* obj )
{
	return obj && obj->hasMetaData( "qRezy.text" );
}

ccPolyline* DrawTool::addText( const CCVector2d& P, const QString& text, UndoItem* undo )
{
	ccHObject* group = drawingGroup( true );
	if ( !group )
	{
		return nullptr;
	}
	// text = „čára“ se dvěma stejnými body (uloží se s projektem, jde přesunout/kopírovat/smazat)
	auto* verts = new ccPointCloud( "vertices" );
	verts->reserve( 2 );
	verts->addPoint( m_frame.to3D( P ).toFloat() );
	verts->addPoint( m_frame.to3D( P ).toFloat() );
	verts->setEnabled( false );
	verts->setGlobalShift( m_shift );
	verts->setGlobalScale( m_scale );
	auto* poly = new ccPolyline( verts );
	poly->addChild( verts );
	poly->addPointIndex( 0, 2 );
	poly->setGlobalShift( m_shift );
	poly->setGlobalScale( m_scale );
	poly->setColor( ccColor::Rgb( 255, 235, 140 ) );
	poly->showColors( true );
	poly->setName( QStringLiteral( "Text: " ) + text );
	poly->setMetaData( "qRezy.text", text );
	poly->setMetaData( Drawing::MetaView, m_frame.viewId );
	poly->setMetaData( "qRezy.fx", m_frame.N.x * m_frame.back );
	poly->setMetaData( "qRezy.fy", m_frame.N.y * m_frame.back );
	poly->setMetaData( "qRezy.fz", m_frame.N.z * m_frame.back );
	group->addChild( poly );
	prepareNewLine( poly );
	m_app->addToDB( poly, false, false, false, false );
	if ( undo )
	{
		Action act;
		act.kind = Action::Add;
		act.id = poly->getUniqueID();
		undo->push_back( act );
	}
	return poly;
}

CCVector2d DrawTool::readableDir( const CCVector2d& dir ) const
{
	// směr textu čitelný NA OBRAZOVCE (podle natočení půdorysu): zleva doprava, svislý zdola nahoru (čitelný zprava);
	// do ~2° od svislice se bere jako svislý, aby text při malém natočení nepřeskakoval
	const double va = m_frame.plan ? viewAngle() : 0.0;
	const CCVector2d scrRight( std::cos( va ), std::sin( va ) );
	const CCVector2d scrUp( -std::sin( va ), std::cos( va ) );
	const double sx = dir.dot( scrRight );
	const double sy = dir.dot( scrUp );
	if ( std::abs( sx ) < ReadableTol ? sy < 0.0 : sx < 0.0 )
	{
		return dir * -1.0;
	}
	return dir;
}

void DrawTool::setRef2Side( int side )
{
	if ( side == m_ref2Side )
	{
		return;
	}
	m_ref2Side = side;
	rebuildViewRef();
	redraw3D();
}

ccPolyline* DrawTool::addTextAt( const CCVector2d& P, const QString& text, double angle, int level )
{
	UndoItem u;
	ccPolyline* poly = addText( P, text, &u );
	if ( poly )
	{
		poly->setMetaData( "qRezy.textAng", angle );
		if ( level > 0 )
		{
			poly->setMetaData( "qRezy.textLevel", level );
		}
		pushUndo( std::move( u ) );
		redraw2D();
	}
	return poly;
}

std::vector<ccPolyline*> DrawTool::rotTargets() const
{
	std::vector<ccPolyline*> t = m_selSet;
	if ( t.empty() && m_sel )
	{
		t.push_back( m_sel );
	}
	return t;
}

double DrawTool::rotAngle() const
{
	const CCVector2d r = m_rotRef - m_base;
	const CCVector2d c = m_cursor - m_base;
	if ( r.norm() < 1e-12 || c.norm() < 1e-12 )
	{
		return 0.0;
	}
	return std::atan2( c.y, c.x ) - std::atan2( r.y, r.x );
}

void DrawTool::rotateItem( ccPolyline* poly, const CCVector2d& C, double ang, UndoItem* undo )
{
	if ( !lineExists( poly ) )
	{
		return;
	}
	const double ca = std::cos( ang );
	const double sa = std::sin( ang );
	auto rot = [&]( const CCVector2d& P ) { const CCVector2d d = P - C; return C + CCVector2d( d.x * ca - d.y * sa, d.x * sa + d.y * ca ); };
	if ( isText( poly ) )
	{
		const CCVector2d P = m_frame.toUV( CCVector3d::fromArray( poly->getPoint( 0 )->u ) );
		if ( isKota( poly ) )
		{
			translateItem( poly, rot( P ) - P, false, undo ); // kóta zůstává svislá, jen se posune hrot
			return;
		}
		if ( isDim( poly ) )
		{
			if ( remakeDim( poly, CCVector2d( 0, 0 ), &C, ang, undo ) )
			{
				removeLine( poly, undo );
			}
			return;
		}
		// text: nová poloha a natočení (přidá se k dosavadnímu)
		const double a0 = poly->hasMetaData( "qRezy.textAng" ) ? poly->getMetaData( "qRezy.textAng" ).toDouble() : 0.0;
		if ( ccPolyline* n = addText( rot( P ), poly->getMetaData( "qRezy.text" ).toString(), undo ) )
		{
			for ( const char* key : { "qRezy.textLevel", "qRezy.textH", "qRezy.imported", "qRezy.textHL" } )
			{
				if ( poly->hasMetaData( key ) )
				{
					n->setMetaData( key, poly->getMetaData( key ) );
				}
			}
			n->setMetaData( "qRezy.textAng", a0 + ang );
			removeLine( poly, undo );
		}
		return;
	}
	std::vector<CCVector2d> pts = polyPoints( poly );
	for ( CCVector2d& P : pts )
	{
		P = rot( P );
	}
	setPolyPoints( poly, pts, undo );
}

void DrawTool::startPlaceNorth()
{
	startPlaceText( QStringLiteral( "S" ), 0.0, 14 );
	m_placeNorth = true;
	updateTip();
}

double DrawTool::northAngle() const
{
	// sever (+y místně) v souřadnicích výkresu: vpravo U, „nahoru“ = V v půdorysu, směr pohledu −N v řezu/pohledu
	const CCVector3d n( 0.0, 1.0, 0.0 );
	const CCVector3d up = m_frame.plan ? m_frame.V : CCVector3d( -m_frame.N.x, -m_frame.N.y, 0.0 );
	const double a = n.dot( m_frame.U );
	const double b = n.dot( up );
	return std::atan2( b, a ) - 1.5707963267948966;
}

void DrawTool::buildNorth( const CCVector2d& C, bool preview, std::vector<std::vector<CCVector2d>>* out )
{
	const double th = northAngle();
	const double c = std::cos( th );
	const double s = std::sin( th );
	auto tr = [&]( double x, double y ) { return C + CCVector2d( c * x - s * y, s * x + c * y ) * m_scale; };
	std::vector<std::vector<CCVector2d>> polys;
	for ( int i = 0; i < NorthData::PolyCount; ++i )
	{
		std::vector<CCVector2d> pts;
		for ( int k = 0; k < NorthData::Polys[i].n; ++k )
		{
			pts.push_back( tr( NorthData::Polys[i].xy[2 * k], NorthData::Polys[i].xy[2 * k + 1] ) );
		}
		polys.push_back( pts );
	}
	if ( preview )
	{
		if ( out )
		{
			*out = polys;
		}
		return;
	}
	UndoItem undo;
	const ccColor::Rgb grey( 128, 128, 128 );
	for ( const std::vector<CCVector2d>& pts : polys )
	{
		if ( ccPolyline* ln = addPolyline( pts, m_category, false, false, &undo ) )
		{
			ln->setName( QStringLiteral( "Severka" ) );
			ln->setMetaData( "qRezy.symLevel", 14 ); // jako ve vzoru (rozpiska)
			ln->setMetaData( "qRezy.symColor", 0 );
			ln->setMetaData( "qRezy.north", true );
			ln->setColor( grey );
		}
	}
	if ( ccPolyline* tx = addText( tr( NorthData::SX, NorthData::SY ), QStringLiteral( "S" ), &undo ) )
	{
		tx->setMetaData( "qRezy.textAng", th );
		tx->setMetaData( "qRezy.textLevel", 14 );
		tx->setMetaData( "qRezy.textH", NorthData::SH );
		tx->setMetaData( "qRezy.textHL", NorthData::SH * m_scale );
	}
	pushUndo( std::move( undo ) );
	m_flash = QStringLiteral( "Severka umístěna (natočená na sever)" );
	redraw2D();
}

DrawTool::SectionMarks DrawTool::sectionMarks() const
{
	// podle vzoru uživatele: čára 1,05 m ven od konce řezové čáry, na vnějším konci trojúhelník (základna 0,525, výška 0,2625)
	// s vrcholem ve směru pohledu, nad čarou písmeno (výška 0,5 m) – A u jednoho konce, A' u druhého
	SectionMarks m;
	ccHObject* group = const_cast<DrawTool*>( this )->drawingGroup( false );
	if ( !group )
	{
		return m;
	}
	struct Sec
	{
		int id;
		CCVector2d A, B, N;
		double offset;
		int kind;
		int no;
		QString name;
	};
	std::vector<Sec> secs;
	for ( unsigned i = 0; i < group->getChildrenNumber(); ++i )
	{
		ccHObject* ch = group->getChild( i );
		if ( !ch->isA( CC_TYPES::POLY_LINE ) || !ch->hasMetaData( "qRezy.secId" ) )
		{
			continue;
		}
		Sec s;
		s.id = ch->getMetaData( "qRezy.secId" ).toInt();
		s.A = CCVector2d( ch->getMetaData( "qRezy.secAx" ).toDouble(), ch->getMetaData( "qRezy.secAy" ).toDouble() );
		s.B = CCVector2d( ch->getMetaData( "qRezy.secBx" ).toDouble(), ch->getMetaData( "qRezy.secBy" ).toDouble() );
		s.N = CCVector2d( ch->getMetaData( "qRezy.secNx" ).toDouble(), ch->getMetaData( "qRezy.secNy" ).toDouble() );
		s.offset = ch->getMetaData( "qRezy.secOffset" ).toDouble();
		s.kind = ch->getMetaData( "qRezy.secKind" ).toInt();
		s.no = ch->hasMetaData( "qRezy.secNo" ) ? ch->getMetaData( "qRezy.secNo" ).toInt() : 0;
		s.name = ch->hasMetaData( "qRezy.secName" ) ? ch->getMetaData( "qRezy.secName" ).toString() : QString();
		if ( s.name.isEmpty() && s.kind == 1 )
		{
			s.name = QStringLiteral( "Pohled %1" ).arg( s.no > 0 ? s.no : s.id );
		}
		secs.push_back( s );
	}
	std::sort( secs.begin(), secs.end(), []( const Sec& a, const Sec& b ) { return a.id < b.id; } );
	const double sc = m_scale;
	const double th = 0.5 * sc;
	m.textHeight = th;
	auto letter = []( int i )
	{
		QString r;
		do
		{
			r.prepend( QChar( 'A' + i % 26 ) );
			i = i / 26 - 1;
		} while ( i >= 0 );
		return r;
	};
	int secIdx = 0; // pořadí jen mezi řezy
	for ( size_t i = 0; i < secs.size(); ++i )
	{
		const Sec& s = secs[i];
		CCVector2d d = s.B - s.A;
		if ( d.norm() < 1e-9 || s.N.norm() < 1e-9 )
		{
			continue;
		}
		d.normalize();
		const CCVector2d dv = s.N * ( -1.0 / s.N.norm() );     // směr pohledu
		const CCVector2d shift = s.N * ( -s.offset * sc / s.N.norm() ); // rovina posunutá ve směru pohledu
		// řez: písmena (podle čísla řezu, jako název „Řez A-A'“), pohled: název výkresu u obou šipek
		QString L;
		QString L2;
		if ( s.kind == 1 )
		{
			L = s.name;
			L2 = s.name;
		}
		else
		{
			L = letter( s.no >= 1 ? s.no - 1 : secIdx );
			L2 = L + QStringLiteral( "'" );
			++secIdx;
		}
		const std::pair<CCVector2d, CCVector2d> ends[2] = { { s.A + shift, d * -1.0 }, { s.B + shift, d } };
		for ( int e = 0; e < 2; ++e )
		{
			const CCVector2d E = ends[e].first;
			const CCVector2d t = ends[e].second; // ven od řezu
			const CCVector2d B1 = E + t * ( 0.525 * sc );
			const CCVector2d B2 = E + t * ( 1.05 * sc );
			const CCVector2d Ap = E + t * ( 0.7875 * sc ) + dv * ( 0.2625 * sc );
			m.segs.push_back( { E, B2 } );
			m.segs.push_back( { B1, Ap } );
			m.segs.push_back( { Ap, B2 } );
			const QString txt = e == 0 ? L : L2;
			const double w = romansAdvance( txt, th );
			// delší název (pohled) se posune ven, aby nezasahoval do čáry řezu
			const double along = std::max( 0.33 * sc, w / 2.0 + 0.1 * sc );
			const CCVector2d Cc = E + t * along + dv * ( 0.29 * sc + th / 2.0 );
			m.texts.push_back( { Cc - CCVector2d( w / 2.0, th / 2.0 ), txt } );
		}
	}
	return m;
}

void DrawTool::startPlaceBeam( const QString& text, int level )
{
	startPlaceText( text, 0.0, level );
	m_placeBeam = true;
	m_step = 0;
	updateTip();
}

DrawTool::BeamGeom DrawTool::beamGeom( const CCVector2d* A, const CCVector2d& bend ) const
{
	// text vodorovně s obrazovkou nad podtržením, podtržení od lomu směrem od odkazové čáry
	BeamGeom g;
	const double va = m_frame.plan ? viewAngle() : 0.0;
	const CCVector2d R( std::cos( va ), std::sin( va ) );
	const CCVector2d U( -std::sin( va ), std::cos( va ) );
	g.ang = va;
	const double h = QSettings().value( QStringLiteral( "qRezy/userTextHeight" ), 0.125 ).toDouble() * m_scale;
	const double tw = romansAdvance( m_placeText, h );
	const double s = ( A && ( bend - *A ).dot( R ) < 0.0 ) ? -1.0 : 1.0;
	const CCVector2d E = bend + R * ( s * ( tw + 0.3 * h ) );
	if ( A )
	{
		g.line.push_back( *A );
	}
	g.line.push_back( bend );
	g.line.push_back( E );
	g.textP = ( s > 0 ? bend + R * ( 0.1 * h ) : E + R * ( 0.2 * h ) ) + U * ( 0.3 * h );
	return g;
}

void DrawTool::buildBeam( const CCVector2d& bend )
{
	const BeamGeom g = beamGeom( &m_beamA, bend );
	UndoItem undo;
	if ( ccPolyline* ln = addPolyline( g.line, 1, false, false, &undo ) ) // hladina PREKLADY
	{
		ln->setMetaData( "qRezy.solid", true ); // odkazová čára plnou čarou (ne styl hladiny)
	}
	if ( ccPolyline* tx = addText( g.textP, m_placeText, &undo ) )
	{
		tx->setMetaData( "qRezy.textAng", g.ang );
		if ( m_placeLevel > 0 )
		{
			tx->setMetaData( "qRezy.textLevel", m_placeLevel );
		}
	}
	pushUndo( std::move( undo ) );
	m_flash = QStringLiteral( "Trám %1 umístěn" ).arg( m_placeText );
	redraw2D();
}

bool DrawTool::heightsFromText( int kind, const QString& text, double& z0, double& z1, double& z2, double zero )
{
	// výšky z textu (mm vůči podlaze z0): 1 „Vp=2060“, 3 „Vs=2650“, 2 „2060“, 6 dveře „2100“, 0 okno „A(B)“ = A okno nad parapetem, B parapet nad podlahou;
	// 4 podlaha „+0,150 (245,320)“ = vůči ±0,000 a Bpv
	static const QRegularExpression num( QStringLiteral( "[-+]?\\d+(?:[.,]\\d+)?" ) );
	std::vector<double> v;
	auto it = num.globalMatch( text );
	while ( it.hasNext() )
	{
		v.push_back( it.next().captured( 0 ).replace( ',', '.' ).toDouble() );
	}
	if ( v.empty() )
	{
		return false;
	}
	switch ( kind )
	{
	case 0:
		if ( v.size() < 2 )
		{
			return false;
		}
		z1 = z0 + std::abs( v[1] ) / 1000.0;
		z2 = z1 + std::abs( v[0] ) / 1000.0;
		return true;
	case 1:
	case 2:
	case 3:
	case 6:
		z1 = z0 + std::abs( v[0] ) / 1000.0;
		z2 = z1;
		return true;
	case 4:
		z0 = v.size() >= 2 ? v[1] : zero + v[0]; // v závorce Bpv, jinak vůči ±0,000
		z1 = z2 = z0;
		return true;
	default:
		return false;
	}
}

void DrawTool::copyHeightMeta( ccHObject* from, ccHObject* to )
{
	static const char* keys[] = { "qRezy.openKind", "qRezy.openA", "qRezy.openB", "qRezy.openZHead", "qRezy.openZFloor", "qRezy.openZSill",
	                              "qRezy.hKind", "qRezy.hZ0", "qRezy.hZ1", "qRezy.hZ2", "qRezy.hZero" };
	for ( const char* k : keys )
	{
		if ( from->hasMetaData( k ) )
		{
			to->setMetaData( k, from->getMetaData( k ) );
		}
	}
}

bool DrawTool::updateHeightMeta( ccHObject* tx, const QString& text )
{
	// po úpravě textu přepočítat uložené výšky (čáry v řezu se posunou s textem)
	if ( tx->hasMetaData( "qRezy.hKind" ) )
	{
		double z0 = tx->getMetaData( "qRezy.hZ0" ).toDouble();
		double z1 = tx->getMetaData( "qRezy.hZ1" ).toDouble();
		double z2 = tx->getMetaData( "qRezy.hZ2" ).toDouble();
		if ( !heightsFromText( tx->getMetaData( "qRezy.hKind" ).toInt(), text, z0, z1, z2, tx->getMetaData( "qRezy.hZero" ).toDouble() ) )
		{
			return false;
		}
		tx->setMetaData( "qRezy.hZ0", z0 );
		tx->setMetaData( "qRezy.hZ1", z1 );
		tx->setMetaData( "qRezy.hZ2", z2 );
		return true;
	}
	if ( tx->hasMetaData( "qRezy.openKind" ) && tx->hasMetaData( "qRezy.openZFloor" ) )
	{
		const bool win = tx->getMetaData( "qRezy.openKind" ).toInt() == 1;
		double z0 = tx->getMetaData( "qRezy.openZFloor" ).toDouble();
		double z1 = z0;
		double z2 = z0;
		if ( !heightsFromText( win ? 0 : 6, text, z0, z1, z2, 0.0 ) )
		{
			return false;
		}
		if ( win )
		{
			tx->setMetaData( "qRezy.openZSill", z1 );
			tx->setMetaData( "qRezy.openZHead", z2 );
		}
		else
		{
			tx->setMetaData( "qRezy.openZHead", z1 );
		}
		return true;
	}
	return true; // bez uložených výšek – nic
}

void DrawTool::startPlaceText( const QString& text, double angle, int level, const QVariantMap& meta )
{
	m_placeMeta = meta;
	m_placeBeam = false;
	m_placeNorth = false;
	m_placeText = text;
	m_placeAng = angle;
	m_placeLevel = level;
	setMode( Mode::PlaceText );
}

CCVector2d DrawTool::placeOrigin( const CCVector2d& c ) const
{
	// kurzor = střed spodní hrany textu
	const double h = QSettings().value( QStringLiteral( "qRezy/userTextHeight" ), 0.125 ).toDouble() * m_scale;
	const double w = 0.8 * h * m_placeText.size();
	return c - CCVector2d( std::cos( m_placeAng ), std::sin( m_placeAng ) ) * ( w / 2.0 );
}

// ---------------------------------------------------------------- rozdělit řeznou čarou

std::vector<std::pair<ccPolyline*, CCVector2d>> DrawTool::breakLineHits( const CCVector2d& A, const CCVector2d& B ) const
{
	std::vector<std::pair<ccPolyline*, CCVector2d>> hits;
	const double L = dist( A, B );
	if ( L < 1e-9 )
	{
		return hits;
	}
	const double minLen = 2.0 * pixelSize();
	for ( const Segment& sg : collectSegments() )
	{
		if ( sg.ref || sg.arc || !sg.poly || isText( sg.poly ) || sg.poly->size() != 2 )
		{
			continue;
		}
		CCVector2d I;
		if ( !lineIntersection( A, B, sg.a, sg.b, I ) )
		{
			continue;
		}
		const double u = paramOn( A, B, I );
		const double t = paramOn( sg.a, sg.b, I );
		const double len = dist( sg.a, sg.b );
		if ( u < 0.0 || u > 1.0 || len < 1e-9 )
		{
			continue;
		}
		if ( t * len <= minLen || ( 1.0 - t ) * len <= minLen )
		{
			continue; // na konci čáry se nic nedělí
		}
		hits.emplace_back( sg.poly, I );
	}
	return hits;
}

// ---------------------------------------------------------------- výšková kóta („kačena“)

void DrawTool::showInfo( ccPolyline* poly )
{
	if ( !poly )
	{
		return;
	}
	auto esc = []( const QString& t ) { return t.toHtmlEscaped(); };
	auto n3 = []( double v ) { return QString::number( v, 'f', 3 ).replace( '.', ',' ); };
	QStringList rows;
	auto row = [&rows, &esc]( const QString& k, const QString& v, bool raw = false ) { rows << QStringLiteral( "<tr><td style='color:#888;padding-right:10px'>%1</td><td>%2</td></tr>" ).arg( esc( k ), raw ? v : esc( v ) ); };
	auto swatch = []( const QColor& c ) { return QStringLiteral( "<span style='background:%1'>&nbsp;&nbsp;&nbsp;&nbsp;</span> " ).arg( c.name() ); };

	const bool dim = isDim( poly );
	const bool text = isText( poly ) && !dim;
	const bool kota = isKota( poly );
	const bool sec = poly->hasMetaData( "qRezy.secId" );
	const bool north = poly->hasMetaData( "qRezy.north" ) || poly->hasMetaData( "qRezy.symLevel" );
	const bool arc = isArc( poly );
	const unsigned n = poly->size();
	const bool hidden = poly->hasMetaData( Drawing::MetaHidden ) && poly->getMetaData( Drawing::MetaHidden ).toBool();

	QString type;
	if ( dim )
		type = QStringLiteral( "Délková kóta" );
	else if ( kota )
		type = QStringLiteral( "Výšková kóta" );
	else if ( text )
		type = QStringLiteral( "Text" );
	else if ( sec )
		type = QStringLiteral( "Značka řezu / pohledu" );
	else if ( north )
		type = QStringLiteral( "Severka (symbol)" );
	else if ( arc )
		type = QStringLiteral( "Oblouk" );
	else if ( n == 2 )
		type = QStringLiteral( "Úsečka" );
	else
		type = QStringLiteral( "Lomená čára (%1 vrcholů)" ).arg( n );
	if ( poly->hasMetaData( "qRezy.imported" ) )
		type += QStringLiteral( " – převzato" );
	row( QStringLiteral( "Typ" ), type );

	// hladina a symbologie DGN
	const Drawing::SymbologyTable table = Drawing::SymbologyTable::load();
	if ( text && !kota )
	{
		const int lvl = poly->hasMetaData( "qRezy.textLevel" ) ? poly->getMetaData( "qRezy.textLevel" ).toInt() : -1;
		const Drawing::Layer* L = nullptr;
		for ( const Drawing::Layer& l : table.list )
		{
			if ( l.sym[0].level == lvl )
			{
				L = &l;
				break;
			}
		}
		if ( L )
			row( QStringLiteral( "Hladina" ), swatch( L->color ) + esc( L->name ) + QStringLiteral( " (DGN hladina %1, barva %2)" ).arg( lvl ).arg( L->sym[0].color ), true );
		else
			row( QStringLiteral( "Hladina" ), lvl >= 0 ? QStringLiteral( "DGN hladina %1 (výchozí textová)" ).arg( lvl ) : QStringLiteral( "výchozí textová hladina" ) );
	}
	else if ( poly->hasMetaData( Drawing::MetaCategory ) )
	{
		const int cat = poly->getMetaData( Drawing::MetaCategory ).toInt();
		const Drawing::Layer* L = Drawing::layerById( cat );
		const int idx = Drawing::layerIndex( cat );
		const DgnV7::Symbology& sy = table.get( cat, hidden );
		QString v = ( L ? swatch( L->color ) + esc( L->name ) : esc( Drawing::categoryName( cat ) ) );
		if ( idx >= 0 )
			v += QStringLiteral( " &nbsp;(F%1)" ).arg( idx + 1 );
		row( QStringLiteral( "Hladina" ), v, true );
		int lvl = sy.level;
		int col = sy.color;
		if ( poly->hasMetaData( "qRezy.symLevel" ) )
			lvl = poly->getMetaData( "qRezy.symLevel" ).toInt();
		if ( poly->hasMetaData( "qRezy.symColor" ) )
			col = poly->getMetaData( "qRezy.symColor" ).toInt();
		QString st = sy.hasLineStyle ? QStringLiteral( "vlastní %1" ).arg( sy.lineStyleId ) : QString::number( sy.style );
		row( QStringLiteral( "DGN" ), QStringLiteral( "hladina %1, barva %2, tloušťka %3, styl %4" ).arg( lvl ).arg( col ).arg( sy.weight ).arg( st ) );
		if ( m_hiddenCats.count( cat ) )
			row( QStringLiteral( "Zobrazení" ), QStringLiteral( "hladina je vypnutá" ) );
	}
	if ( !text && !kota && !dim )
		row( QStringLiteral( "Čára" ), hidden ? QStringLiteral( "zakrytá (čárkovaná)" ) : QStringLiteral( "plná" ) );
	const int view = poly->hasMetaData( Drawing::MetaView ) ? poly->getMetaData( Drawing::MetaView ).toInt() : 0;
	row( QStringLiteral( "Výkres" ), view == 0 ? QStringLiteral( "půdorys" ) : QStringLiteral( "řez / pohled č. %1" ).arg( view ) );

	if ( text )
	{
		row( QStringLiteral( "Text" ), poly->getMetaData( "qRezy.text" ).toString() );
		if ( poly->hasMetaData( "qRezy.textH" ) )
			row( QStringLiteral( "Výška písma" ), QStringLiteral( "%1 m" ).arg( n3( poly->getMetaData( "qRezy.textH" ).toDouble() ) ) );
		if ( poly->hasMetaData( "qRezy.textAng" ) )
			row( QStringLiteral( "Natočení" ), QStringLiteral( "%1°" ).arg( QString::number( poly->getMetaData( "qRezy.textAng" ).toDouble() * 57.29577951308232, 'f', 2 ).replace( '.', ',' ) ) );
	}
	if ( kota || dim )
	{
		const KotaGeom g = symGeom( poly );
		row( QStringLiteral( "Hladina" ), QStringLiteral( "kóty (DGN hladina %1, barva %2)" ).arg( m_kotaLevel ).arg( m_kotaColor ) );
		row( QStringLiteral( "Hodnota" ), g.texts.join( QStringLiteral( " / " ) ) );
		if ( dim )
		{
			row( QStringLiteral( "Zaokrouhlení" ), QStringLiteral( "po %1 mm" ).arg( std::max( 1, poly->getMetaData( "qRezy.dimRound" ).toInt() ) ) );
			row( QStringLiteral( "Text" ), poly->hasMetaData( "qRezy.dimT" ) ? QStringLiteral( "umístěn ručně" ) : QStringLiteral( "automaticky" ) );
		}
	}
	if ( sec )
	{
		const QString nm = poly->getMetaData( "qRezy.secName" ).toString();
		const int kind = poly->getMetaData( "qRezy.secKind" ).toInt();
		row( QStringLiteral( "Řez / pohled" ), QStringLiteral( "%1 (%2)" ).arg( nm, kind == 1 ? QStringLiteral( "pohled" ) : QStringLiteral( "řez" ) ) );
	}

	// délka a body
	if ( !text && !kota && !dim && n >= 2 )
	{
		double L = 0.0;
		for ( unsigned k = 0; k + 1 < n; ++k )
		{
			const CCVector2d A = m_frame.toUV( CCVector3d::fromArray( poly->getPoint( k )->u ) );
			const CCVector2d B = m_frame.toUV( CCVector3d::fromArray( poly->getPoint( k + 1 )->u ) );
			L += ( B - A ).norm();
		}
		row( QStringLiteral( "Délka" ), QStringLiteral( "%1 m" ).arg( n3( L / m_scale ) ) );
		if ( n == 2 && !arc )
		{
			const CCVector2d A = m_frame.toUV( CCVector3d::fromArray( poly->getPoint( 0 )->u ) );
			const CCVector2d B = m_frame.toUV( CCVector3d::fromArray( poly->getPoint( 1 )->u ) );
			const CCVector2d d = ( B - A ) / m_scale;
			if ( m_frame.plan )
				row( QStringLiteral( "ΔX, ΔY" ), QStringLiteral( "%1 m, %2 m" ).arg( n3( d.x ), n3( d.y ) ) );
			else
				row( QStringLiteral( "Vodorovně, výškově" ), QStringLiteral( "%1 m, %2 m" ).arg( n3( d.x ), n3( d.y ) ) );
		}
	}
	if ( n >= 1 )
	{
		QString pts;
		const unsigned shown = ( text || kota || dim ) ? 1u : std::min( n, 12u );
		for ( unsigned k = 0; k < shown; ++k )
		{
			const CCVector3d P = CCVector3d::fromArray( poly->getPoint( k )->u ) / m_scale - m_shift;
			if ( m_frame.plan )
				pts += QStringLiteral( "%1: &nbsp;%2 &nbsp;%3<br>" ).arg( k + 1 ).arg( n3( P.x ), n3( P.y ) );
			else
				pts += QStringLiteral( "%1: &nbsp;%2 &nbsp;%3 &nbsp;Z %4<br>" ).arg( k + 1 ).arg( n3( P.x ), n3( P.y ), n3( P.z ) );
		}
		if ( n > shown && !( text || kota || dim ) )
			pts += QStringLiteral( "… (%1 dalších)" ).arg( n - shown );
		row( text ? QStringLiteral( "Počátek (X Y)" ) : ( m_frame.plan ? QStringLiteral( "Body (X Y)" ) : QStringLiteral( "Body (X Y Z)" ) ), pts, true );
	}

	if ( !m_infoDlg )
	{
		QWidget* parent = m_app ? m_app->getMainWindow() : nullptr;
		m_infoDlg = new QDialog( parent, Qt::Tool );
		m_infoDlg->setWindowTitle( QStringLiteral( "Informace o prvku" ) );
		m_infoDlg->setAttribute( Qt::WA_DeleteOnClose );
		auto* lay = new QVBoxLayout( m_infoDlg );
		lay->setContentsMargins( 6, 6, 6, 6 );
		m_infoText = new QTextBrowser( m_infoDlg );
		m_infoText->setOpenLinks( false );
		lay->addWidget( m_infoText );
		m_infoDlg->resize( 420, 360 );
	}
	m_infoText->setHtml( QStringLiteral( "<table cellspacing='2'>%1</table>" ).arg( rows.join( QString() ) ) );
	m_infoDlg->show();
	m_infoDlg->raise();
}

// ---------------------------------------------------------------- délková kóta

bool DrawTool::isDim( const ccHObject* obj )
{
	return obj && obj->hasMetaData( "qRezy.dim" );
}

DrawTool::KotaGeom DrawTool::symGeom( const ccPolyline* poly ) const
{
	return isDim( poly ) ? dimGeom( poly ) : kotaGeom( poly );
}

void DrawTool::setDimOrient( int o )
{
	m_dimOrient = std::max( 0, std::min( 2, o ) );
	QSettings().setValue( QStringLiteral( "qRezy/dimOrient" ), m_dimOrient );
	updateTip();
}

void DrawTool::setDimRound( int mm )
{
	m_dimRound = std::max( 1, mm );
	QSettings().setValue( QStringLiteral( "qRezy/dimRound" ), m_dimRound );
	updateTip();
}

void DrawTool::setDimTextManual( bool on )
{
	m_dimTextManual = on;
	QSettings().setValue( QStringLiteral( "qRezy/dimTextManual" ), on );
}

CCVector2d DrawTool::dimDirFor( const CCVector2d& A, const CCVector2d& B ) const
{
	const double ang = viewAngle();
	const CCVector2d d0( std::cos( ang ), std::sin( ang ) ); // vodorovně na obrazovce
	const CCVector2d d1( -d0.y, d0.x );                      // svisle na obrazovce
	if ( m_dimOrient == 1 )
	{
		return d0;
	}
	if ( m_dimOrient == 2 )
	{
		return d1;
	}
	CCVector2d d = B - A;
	if ( d.norm() < 1e-12 )
	{
		return d0;
	}
	d.normalize();
	return d;
}

DrawTool::KotaGeom DrawTool::dimGeom( const CCVector3d& A, const CCVector3d& B, const CCVector3d& L, const CCVector3d& D, const CCVector3d& U, const CCVector3d& V, double textT, int roundMm ) const
{
	KotaGeom g;
	CCVector3d d = D;
	if ( d.norm() < 1e-12 )
	{
		d = U;
	}
	d.normalize();
	const CCVector3d n = U.cross( V );         // normála roviny výkresu
	CCVector3d perp = n.cross( d );            // v rovině kolmo ke kótovací čáře
	perp.normalize();
	const double th = QSettings().value( QStringLiteral( "qRezy/userTextHeight" ), 0.125 ).toDouble() * m_scale; // jako popisy překladů a otvorů
	const double hA = ( L - A ).dot( perp );
	const double len = ( B - A ).dot( d );
	const CCVector3d A1 = A + perp * hA;       // pata na kótovací čáře
	const CCVector3d B1 = A1 + d * len;
	const double hB = ( B1 - B ).dot( perp );
	const double ext = 0.4 * th;               // přesah vynášecí čáry za kótovací (~5 cm)
	if ( std::abs( hA ) > 1e-9 )
	{
		g.segs.push_back( A );
		g.segs.push_back( A1 + perp * ( hA > 0 ? ext : -ext ) );
	}
	if ( std::abs( hB ) > 1e-9 )
	{
		g.segs.push_back( B );
		g.segs.push_back( B1 + perp * ( hB > 0 ? ext : -ext ) );
	}
	g.segs.push_back( A1 );
	g.segs.push_back( B1 );
	// text čitelný zleva doprava, svislý zdola nahoru (vlevo od čáry); „nahoru“ = vlevo od směru textu
	// (v půdorysu podle natočení pohledu – čitelně NA OBRAZOVCE, ne podle os výkresu)
	CCVector3d Dt = d;
	{
		const double va = m_frame.plan ? viewAngle() : 0.0;
		const CCVector3d scrR = U * std::cos( va ) + V * std::sin( va );
		const CCVector3d scrU = V * std::cos( va ) - U * std::sin( va );
		const double du = d.dot( scrR );
		const double dv = d.dot( scrU );
		if ( std::abs( du ) < ReadableTol ? dv < 0.0 : du < 0.0 )
		{
			Dt = -d;
		}
	}
	const CCVector3d Up = n.cross( Dt );
	// zarážky: šikmé čárky 45° přes průsečík, délka ≈ výška písma
	CCVector3d td = Dt + Up;
	td.normalize();
	for ( const CCVector3d& P : { A1, B1 } )
	{
		g.segs.push_back( P - td * ( 0.5 * th ) );
		g.segs.push_back( P + td * ( 0.5 * th ) );
	}
	// hodnota v mm, zaokrouhlená (výchozí na cm)
	const double r = std::max( 1, roundMm );
	const double mm = std::abs( len ) / m_scale * 1000.0;
	const QString txt = QString::number( static_cast<long long>( std::llround( mm / r ) * static_cast<long long>( r ) ) );
	const double w = romansAdvance( txt, th );
	const double gap = 0.5 * th;
	CCVector3d C = ( A1 + B1 ) * 0.5;
	if ( !std::isnan( textT ) )
	{
		C = A1 + d * textT; // ručně umístěný text (střed)
	}
	else if ( w + 1.2 * th > std::abs( len ) )
	{
		// nevejde se mezi zarážky → za konec na straně čtení
		const CCVector3d E = ( ( B1 - A1 ).dot( Dt ) >= 0 ) ? B1 : A1;
		C = E + Dt * ( 0.5 * th + 0.5 * w );
	}
	g.texts << txt;
	g.textPos.push_back( C - Dt * ( 0.5 * w ) + Up * gap );
	g.textH = th;
	g.textDir = Dt;
	g.textUp = Up;
	return g;
}

DrawTool::KotaGeom DrawTool::dimGeom( const ccPolyline* poly ) const
{
	auto v3 = [poly]( const char* x, const char* y, const char* z ) { return CCVector3d( poly->getMetaData( x ).toDouble(), poly->getMetaData( y ).toDouble(), poly->getMetaData( z ).toDouble() ); };
	const CCVector3d A = CCVector3d::fromArray( poly->getPoint( 0 )->u );
	const double t = poly->hasMetaData( "qRezy.dimT" ) ? poly->getMetaData( "qRezy.dimT" ).toDouble() : std::numeric_limits<double>::quiet_NaN();
	return dimGeom( A, A + v3( "qRezy.dbx", "qRezy.dby", "qRezy.dbz" ), A + v3( "qRezy.dlx", "qRezy.dly", "qRezy.dlz" ), v3( "qRezy.ddx", "qRezy.ddy", "qRezy.ddz" ),
	                v3( "qRezy.kux", "qRezy.kuy", "qRezy.kuz" ), v3( "qRezy.kvx", "qRezy.kvy", "qRezy.kvz" ), t, std::max( 1, poly->getMetaData( "qRezy.dimRound" ).toInt() ) );
}

ccPolyline* DrawTool::addDim( const CCVector3d& A, const CCVector3d& B, const CCVector3d& L, const CCVector3d& D, double textT, int roundMm, UndoItem* undo, const ccPolyline* like )
{
	ccPolyline* poly = addText( m_frame.toUV( A ), QString(), undo );
	if ( !poly )
	{
		return nullptr;
	}
	(void)like;
	poly->setName( QStringLiteral( "Kóta délková" ) );
	poly->setMetaData( "qRezy.dim", true );
	const CCVector3d dB = B - A;
	const CCVector3d dL = L - A;
	poly->setMetaData( "qRezy.dbx", dB.x );
	poly->setMetaData( "qRezy.dby", dB.y );
	poly->setMetaData( "qRezy.dbz", dB.z );
	poly->setMetaData( "qRezy.dlx", dL.x );
	poly->setMetaData( "qRezy.dly", dL.y );
	poly->setMetaData( "qRezy.dlz", dL.z );
	poly->setMetaData( "qRezy.ddx", D.x );
	poly->setMetaData( "qRezy.ddy", D.y );
	poly->setMetaData( "qRezy.ddz", D.z );
	poly->setMetaData( "qRezy.kux", m_frame.U.x );
	poly->setMetaData( "qRezy.kuy", m_frame.U.y );
	poly->setMetaData( "qRezy.kuz", m_frame.U.z );
	poly->setMetaData( "qRezy.kvx", m_frame.V.x );
	poly->setMetaData( "qRezy.kvy", m_frame.V.y );
	poly->setMetaData( "qRezy.kvz", m_frame.V.z );
	poly->setMetaData( "qRezy.dimRound", roundMm );
	if ( !std::isnan( textT ) )
	{
		poly->setMetaData( "qRezy.dimT", textT );
	}
	return poly;
}

ccPolyline* DrawTool::addDimUV( const CCVector2d& A, const CCVector2d& B, const CCVector2d& L, const CCVector2d& D, double textT, UndoItem* undo )
{
	auto v = [this]( const CCVector2d& w ) { return m_frame.U * w.x + m_frame.V * w.y; };
	const CCVector3d A3 = m_frame.to3D( A );
	return addDim( A3, A3 + v( B - A ), A3 + v( L - A ), v( D ), textT, m_dimRound, undo );
}

ccPolyline* DrawTool::remakeDim( const ccPolyline* poly, const CCVector2d& shift, const CCVector2d* rotC, double ang, UndoItem* undo )
{
	auto uv = [this]( const CCVector3d& w ) { return CCVector2d( w.dot( m_frame.U ), w.dot( m_frame.V ) ); };
	auto v3 = [poly]( const char* x, const char* y, const char* z ) { return CCVector3d( poly->getMetaData( x ).toDouble(), poly->getMetaData( y ).toDouble(), poly->getMetaData( z ).toDouble() ); };
	CCVector2d A = m_frame.toUV( CCVector3d::fromArray( poly->getPoint( 0 )->u ) );
	CCVector2d dB = uv( v3( "qRezy.dbx", "qRezy.dby", "qRezy.dbz" ) );
	CCVector2d dL = uv( v3( "qRezy.dlx", "qRezy.dly", "qRezy.dlz" ) );
	CCVector2d D = uv( v3( "qRezy.ddx", "qRezy.ddy", "qRezy.ddz" ) );
	if ( rotC )
	{
		const double ca = std::cos( ang );
		const double sa = std::sin( ang );
		auto rv = [&]( const CCVector2d& w ) { return CCVector2d( w.x * ca - w.y * sa, w.x * sa + w.y * ca ); };
		A = *rotC + rv( A - *rotC );
		dB = rv( dB );
		dL = rv( dL );
		D = rv( D );
	}
	A += shift;
	auto v = [this]( const CCVector2d& w ) { return m_frame.U * w.x + m_frame.V * w.y; };
	const CCVector3d A3 = m_frame.to3D( A );
	const double t = poly->hasMetaData( "qRezy.dimT" ) ? poly->getMetaData( "qRezy.dimT" ).toDouble() : std::numeric_limits<double>::quiet_NaN();
	return addDim( A3, A3 + v( dB ), A3 + v( dL ), v( D ), t, std::max( 1, poly->getMetaData( "qRezy.dimRound" ).toInt() ), undo, poly );
}

bool DrawTool::dimEnds( const ccPolyline* poly, CCVector2d& a, CCVector2d& b ) const
{
	if ( !isDim( poly ) || poly->size() == 0 )
	{
		return false;
	}
	const CCVector3d A = CCVector3d::fromArray( poly->getPoint( 0 )->u );
	const CCVector3d dB( poly->getMetaData( "qRezy.dbx" ).toDouble(), poly->getMetaData( "qRezy.dby" ).toDouble(), poly->getMetaData( "qRezy.dbz" ).toDouble() );
	a = m_frame.toUV( A );
	b = m_frame.toUV( A + dB );
	return true;
}

ccPolyline* DrawTool::moveDimEnd( ccPolyline* poly, int end, const CCVector2d& P, UndoItem* undo )
{
	CCVector2d a;
	CCVector2d b;
	if ( !lineExists( poly ) || !dimEnds( poly, a, b ) )
	{
		return nullptr;
	}
	auto uv = [this]( const CCVector3d& w ) { return CCVector2d( w.dot( m_frame.U ), w.dot( m_frame.V ) ); };
	const CCVector2d L = a + uv( CCVector3d( poly->getMetaData( "qRezy.dlx" ).toDouble(), poly->getMetaData( "qRezy.dly" ).toDouble(), poly->getMetaData( "qRezy.dlz" ).toDouble() ) );
	CCVector2d D = uv( CCVector3d( poly->getMetaData( "qRezy.ddx" ).toDouble(), poly->getMetaData( "qRezy.ddy" ).toDouble(), poly->getMetaData( "qRezy.ddz" ).toDouble() ) );
	if ( D.norm() > 1e-12 )
	{
		D.normalize();
	}
	// zarovnaná kóta (směr podle bodů) se natočí podle nových bodů, vodorovná / svislá směr drží
	CCVector2d ab = b - a;
	const bool aligned = ab.norm() > 1e-9 && std::abs( ab.x * D.y - ab.y * D.x ) / ab.norm() < 1e-6;
	const CCVector2d na = end == 0 ? P : a;
	const CCVector2d nb = end == 0 ? b : P;
	if ( ( nb - na ).norm() < 1e-6 * m_scale )
	{
		return nullptr;
	}
	if ( aligned )
	{
		D = ( nb - na ) / ( nb - na ).norm();
	}
	const double t = poly->hasMetaData( "qRezy.dimT" ) ? poly->getMetaData( "qRezy.dimT" ).toDouble() : std::numeric_limits<double>::quiet_NaN();
	const int r = std::max( 1, poly->getMetaData( "qRezy.dimRound" ).toInt() );
	auto v = [this]( const CCVector2d& w ) { return m_frame.U * w.x + m_frame.V * w.y; };
	const CCVector3d A3 = m_frame.to3D( na );
	ccPolyline* n = addDim( A3, A3 + v( nb - na ), A3 + v( L - na ), v( D ), t, r, undo, poly );
	if ( n )
	{
		removeLine( poly, undo );
	}
	return n;
}

// ---------------------------------------------------------------- úpravy oblouků


bool DrawTool::arcOf( ccPolyline* poly, ArcP& o ) const
{
	if ( !isArc( poly ) || !lineExists( poly ) || poly->size() < 3 )
	{
		return false;
	}
	const unsigned n = poly->size();
	const CCVector2d S = m_frame.toUV( CCVector3d::fromArray( poly->getPoint( 0 )->u ) );
	const CCVector2d M = m_frame.toUV( CCVector3d::fromArray( poly->getPoint( n / 2 )->u ) );
	const CCVector2d E = m_frame.toUV( CCVector3d::fromArray( poly->getPoint( n - 1 )->u ) );
	return arcFrom3( S, M, E, o.c, o.r, o.a0, o.sw );
}

double DrawTool::arcFwd( const ArcP& a, const CCVector2d& P )
{
	const double ang = std::atan2( P.y - a.c.y, P.x - a.c.x );
	double d = std::fmod( ( a.sw >= 0 ? 1.0 : -1.0 ) * ( ang - a.a0 ), TwoPi );
	if ( d < 0 )
		d += TwoPi;
	return d;
}

ccPolyline* DrawTool::addArcLike( ccPolyline* like, const CCVector2d& c, double r, double a0, double sw, UndoItem* undo )
{
	if ( std::abs( sw ) * r < 1e-6 * m_scale )
	{
		return nullptr;
	}
	const int cat = like->getMetaData( Drawing::MetaCategory ).toInt();
	const bool hid = like->getMetaData( Drawing::MetaHidden ).toBool();
	return addPolyline( arcPoints( c, r, a0, sw ), cat, hid, true, undo );
}

bool DrawTool::arcEditGeom( ArcP& out ) const
{
	ArcP a;
	if ( !m_hasCursor || !arcOf( m_sel, a ) || ( m_cursor - a.c ).norm() < 1e-9 )
	{
		return false;
	}
	const double sgn = a.sw >= 0 ? 1.0 : -1.0;
	const double f = arcFwd( a, m_cursor );
	out = a;
	if ( m_selEnd == 1 )
	{
		// konec po kružnici ke kurzoru, začátek zůstává
		if ( f * a.r < 1e-6 * m_scale )
			return false;
		out.sw = sgn * f;
	}
	else
	{
		// začátek ke kurzoru, konec zůstává
		const double aEnd = a.a0 + a.sw;
		const double ang = std::atan2( m_cursor.y - a.c.y, m_cursor.x - a.c.x );
		double m = std::fmod( sgn * ( aEnd - ang ), TwoPi );
		if ( m < 0 )
			m += TwoPi;
		if ( m * a.r < 1e-6 * m_scale )
			return false;
		out.a0 = ang;
		out.sw = sgn * m;
	}
	return true;
}

bool DrawTool::isKota( const ccHObject* obj )
{
	return obj && obj->hasMetaData( "qRezy.kota" );
}

void DrawTool::setKotaFormat( int f )
{
	m_kotaFmt = std::max( 0, std::min( 2, f ) );
	QSettings().setValue( QStringLiteral( "qRezy/kotaFormat" ), m_kotaFmt );
	updateTip();
	updateStatus();
}

void DrawTool::setKotaScale( int n )
{
	m_kotaScale = std::max( 1, n );
	QSettings().setValue( QStringLiteral( "qRezy/kotaScale" ), m_kotaScale );
	updateTip();
}

double DrawTool::heightOf( const CCVector3d& local ) const
{
	return local.z / m_scale - m_shift.z;
}

DrawTool::KotaGeom DrawTool::kotaGeom( const CCVector3d& tip, const CCVector3d& U, const CCVector3d& V, int side, int fmt, int scale ) const
{
	// rozměry v mm na papíře (podle výkresu uživatele v 1:70: čára 0,70 m, text 0,18 m)
	const double f = scale / 1000.0 * m_scale; // mm → lokální jednotky
	const double s = side < 0 ? -1.0 : 1.0;
	auto P = [&]( double x, double y ) { return tip + U * ( x * f ) + V * ( y * f ); };
	KotaGeom g;
	const double halfBase = 5.05;
	const double arm = 2.65;
	const double stem = 5.9;
	const double shelf = 8.05;
	const double th = 180.0 / std::max( 1, scale ); // písmo vždy 0,18 m (šířka 0,09 m – poměr šířky v DGN)
	const double gap = 0.7;
	g.segs = { P( -halfBase, 0 ), P( halfBase, 0 ),
	           P( -arm, arm ), tip, tip, P( arm, arm ),
	           tip, P( 0, stem ), P( 0, stem ), P( s * shelf, stem ) };
	g.textH = th * f;
	const double x0 = s > 0 ? 0.25 : -shelf;
	// zaokrouhleno na cm, vypsáno na 3 desetinná místa
	const double hRaw = heightOf( tip );
	const double zero = m_zeroProvider ? m_zeroProvider() : 0.0;
	const double h = std::round( hRaw * 100.0 ) / 100.0;
	const QString bpv = QString::number( h, 'f', 3 );
	const double r = std::round( ( hRaw - zero ) * 100.0 ) / 100.0;
	const QString loc = std::abs( r ) < 0.0005 ? QStringLiteral( "±0.000" ) : ( ( r > 0 ? QStringLiteral( "+" ) : QStringLiteral( "-" ) ) + QString::number( std::abs( r ), 'f', 3 ) );
	if ( fmt == 0 )
	{
		g.texts << bpv;
		g.textPos.push_back( P( x0, stem + gap ) );
	}
	else if ( fmt == 1 )
	{
		g.texts << loc;
		g.textPos.push_back( P( x0, stem + gap ) );
	}
	else
	{
		g.texts << loc << bpv; // místní nad poličkou, Bpv pod ní
		g.textPos.push_back( P( x0, stem + gap ) );
		g.textPos.push_back( P( x0, stem - gap - th ) );
	}
	return g;
}

DrawTool::KotaGeom DrawTool::kotaGeom( const ccPolyline* poly ) const
{
	const CCVector3d tip = CCVector3d::fromArray( poly->getPoint( 0 )->u );
	const CCVector3d U( poly->getMetaData( "qRezy.kux" ).toDouble(), poly->getMetaData( "qRezy.kuy" ).toDouble(), poly->getMetaData( "qRezy.kuz" ).toDouble() );
	const CCVector3d V( poly->getMetaData( "qRezy.kvx" ).toDouble(), poly->getMetaData( "qRezy.kvy" ).toDouble(), poly->getMetaData( "qRezy.kvz" ).toDouble() );
	return kotaGeom( tip, U, V, poly->getMetaData( "qRezy.kotaSide" ).toInt(), poly->getMetaData( "qRezy.kotaFmt" ).toInt(), std::max( 1, poly->getMetaData( "qRezy.kotaScale" ).toInt() ) );
}

ccPolyline* DrawTool::addKota( const CCVector2d& P, int side, int fmt, int scale, UndoItem* undo, const ccPolyline* like )
{
	ccPolyline* poly = addText( P, QString(), undo );
	if ( !poly )
	{
		return nullptr;
	}
	poly->setName( QStringLiteral( "Kóta" ) );
	poly->setMetaData( "qRezy.kota", true );
	poly->setMetaData( "qRezy.kotaSide", side < 0 ? -1 : 1 );
	poly->setMetaData( "qRezy.kotaFmt", fmt );
	poly->setMetaData( "qRezy.kotaScale", scale );
	CCVector3d U = m_frame.U;
	CCVector3d V = m_frame.V;
	if ( like && isKota( like ) )
	{
		U = CCVector3d( like->getMetaData( "qRezy.kux" ).toDouble(), like->getMetaData( "qRezy.kuy" ).toDouble(), like->getMetaData( "qRezy.kuz" ).toDouble() );
		V = CCVector3d( like->getMetaData( "qRezy.kvx" ).toDouble(), like->getMetaData( "qRezy.kvy" ).toDouble(), like->getMetaData( "qRezy.kvz" ).toDouble() );
	}
	poly->setMetaData( "qRezy.kux", U.x );
	poly->setMetaData( "qRezy.kuy", U.y );
	poly->setMetaData( "qRezy.kuz", U.z );
	poly->setMetaData( "qRezy.kvx", V.x );
	poly->setMetaData( "qRezy.kvy", V.y );
	poly->setMetaData( "qRezy.kvz", V.z );
	return poly;
}

void DrawTool::setReference( int viewId, bool snap )
{
	m_refView = viewId;
	m_refSnap = snap;
	updateLineVisibility();
	rebuildViewRef();
	redraw3D();
}

bool DrawTool::layerHidden( const ccHObject* obj ) const
{
	if ( !obj || ( m_hiddenCats.empty() ) )
	{
		return false;
	}
	if ( obj->hasMetaData( Drawing::MetaCategory ) && m_hiddenCats.count( obj->getMetaData( Drawing::MetaCategory ).toInt() ) )
	{
		return true;
	}
	if ( isText( obj ) && !isSymbol( obj ) && obj->hasMetaData( "qRezy.textLevel" ) )
	{
		return m_hiddenLevels.count( obj->getMetaData( "qRezy.textLevel" ).toInt() ) > 0;
	}
	return false;
}

void DrawTool::setGuideRoomOnly( bool on )
{
	m_guideRoomOnly = on;
	rebuildViewRef();
	redraw3D();
}

void DrawTool::setGuideLayersOff( const std::set<int>& cats )
{
	m_guideOff = cats;
	rebuildViewRef();
	redraw3D();
}

void DrawTool::setHiddenLayers( const std::set<int>& cats )
{
	m_hiddenCats = cats;
	m_hiddenLevels.clear();
	for ( const Drawing::Layer& L : Drawing::layers() )
	{
		if ( cats.count( L.id ) )
		{
			m_hiddenLevels.insert( L.sym[0].level );
		}
	}
	setSelection( {} );
	updateLineVisibility();
	rebuildViewRef();
	redraw3D();
}

void DrawTool::setPlanRefColor( bool on )
{
	m_planRefColor = on;
	updateLineVisibility();
	redraw3D();
}

void DrawTool::setGuideDepth( double m )
{
	m_guideDepth = std::max( 0.05, m );
	rebuildViewRef();
	redraw3D();
}

void DrawTool::setProbe( bool on )
{
	m_probeOn = on;
	m_probeHas = false;
	if ( !on )
	{
		m_probeTimer->stop();
	}
	if ( m_win )
	{
		updateTip();
	}
	redraw2D();
}

void DrawTool::setViewRefOptions( double shiftM, bool color, int guideMode )
{
	m_viewRefShift = shiftM;
	m_viewRefColor = color;
	m_viewRefGuideMode = guideMode;
	rebuildViewRef();
	redraw3D();
}

void DrawTool::rebuildViewRef()
{
	++m_drawVersion;
	PerfScope perf_( "rebuildViewRef" );
	m_viewRef.clear();
	m_viewRefGuideU.clear();
	m_viewRef2.clear();
	m_viewRefHGuides.clear();
	ccHObject* group = drawingGroup( false );
	if ( m_frame.plan || !group )
	{
		refreshLayer();
		return;
	}
	// půdorys promítnutý pod pohled: u = podél pohledu (sedí 1:1), hloubka k pozorovateli = svisle,
	// strana k pozorovateli (líc) nahoře v m_viewRefShift od ±0,000
	const CCVector3d Uh( m_frame.U.x, m_frame.U.y, 0.0 );
	const CCVector3d Nh( m_frame.N.x, m_frame.N.y, 0.0 );
	const double dPlane = m_frame.front - m_frame.back; // rovina řezu / pohledu (posun) v souřadnici d
	struct Raw
	{
		double u0, d0, u1, d1;
		ccColor::Rgb c;
		CCVector2d a, b; //!< půdorys (x, y)
		bool wall = false; //!< plná čára hladiny ZDI (zakrývá pohled pro vodicí čáry „viditelné“)
		bool arc = false;  //!< úsek oblouku (vodicí čáry z něj nevedou)
		bool noGuide = false; //!< hladina vypnutá pro vodicí čáry
	};
	std::vector<Raw> raw;
	double dMax = -1e300;
	double vMaxView = 0.0; //!< nejvyšší čára pohledu (horní konec vodicích čar)
	double uMinView = 1e300;
	double uMaxView = -1e300;
	std::vector<ccPolyline*> ref2Polys;
	for ( unsigned i = 0; i < group->getChildrenNumber(); ++i )
	{
		ccHObject* ch = group->getChild( i );
		if ( !ch->isA( CC_TYPES::POLY_LINE ) )
		{
			continue;
		}
		const int view = ch->hasMetaData( Drawing::MetaView ) ? ch->getMetaData( Drawing::MetaView ).toInt() : 0;
		auto* poly = static_cast<ccPolyline*>( ch );
		if ( view == m_frame.viewId )
		{
			for ( unsigned k = 0; k < poly->size(); ++k )
			{
				const CCVector2d uv = m_frame.toUV( CCVector3d::fromArray( poly->getPoint( k )->u ) );
				vMaxView = std::max( vMaxView, uv.y );
				uMinView = std::min( uMinView, uv.x );
				uMaxView = std::max( uMaxView, uv.x );
			}
			continue;
		}
		if ( layerHidden( ch ) || ch->hasMetaData( "qRezy.north" ) || isSymbol( ch ) ) // severka a kóty do reference nepatří
		{
			continue;
		}
		if ( view >= 0 && view == m_ref2View && !isText( ch ) && !isKota( ch ) && poly->hasMetaData( Drawing::MetaCategory ) )
		{
			ref2Polys.push_back( poly );
			continue;
		}
		if ( m_refView < 0 || view != m_refView || isText( ch ) || isKota( ch ) )
		{
			continue;
		}
		if ( ch->hasMetaData( Drawing::MetaCategory ) )
		{
			// popisy (kóty otvorů POP_DVERE, popis místnosti POP_MISTN, POP_CISLA_MISTN) v referenci ani vodicích čarách ne
			const int c = ch->getMetaData( Drawing::MetaCategory ).toInt();
			if ( c == 8 || c == 9 || c == 10 )
			{
				continue;
			}
		}
		const ccColor::Rgb col = m_viewRefColor ? poly->getColor() : ccColor::Rgb( 140, 140, 140 );
		const bool wall = ch->hasMetaData( Drawing::MetaCategory ) && ch->getMetaData( Drawing::MetaCategory ).toInt() == Drawing::Walls
		                  && !( ch->hasMetaData( Drawing::MetaHidden ) && ch->getMetaData( Drawing::MetaHidden ).toBool() );
		const bool arcPoly = isArc( poly );
		const bool noGuide = ch->hasMetaData( "qRezy.solid" ) // odkazová čára trámu
		                     || ( ch->hasMetaData( Drawing::MetaCategory ) && m_guideOff.count( ch->getMetaData( Drawing::MetaCategory ).toInt() ) > 0 );
		const unsigned n = poly->size();
		const unsigned segN = poly->isClosed() ? n : ( n > 0 ? n - 1 : 0 );
		for ( unsigned k = 0; k < segN; ++k )
		{
			const CCVector3d A3 = CCVector3d::fromArray( poly->getPoint( k )->u );
			const CCVector3d B3 = CCVector3d::fromArray( poly->getPoint( ( k + 1 ) % n )->u );
			const CCVector3d A = A3 - m_frame.O;
			const CCVector3d B = B3 - m_frame.O;
			Raw r{ A.dot( Uh ), A.dot( Nh ), B.dot( Uh ), B.dot( Nh ), col, CCVector2d( A3.x, A3.y ), CCVector2d( B3.x, B3.y ), wall, arcPoly, noGuide };
			dMax = std::max( { dMax, r.d0, r.d1 } );
			raw.push_back( r );
		}
	}
	for ( const Raw& r : raw )
	{
		// rozsah pohledu včetně půdorysu pod ním (reference vedle se nepřekrývá)
		uMinView = std::min( { uMinView, r.u0, r.u1 } );
		uMaxView = std::max( { uMaxView, r.u0, r.u1 } );
	}
	if ( uMinView > uMaxView )
	{
		uMinView = 0.0;
		uMaxView = 10.0 * m_scale;
	}
	const double top = m_viewRefShift * m_scale;
	m_viewRefGuideTop = std::max( { vMaxView, top, 15.0 * m_scale } ) + 1.0 * m_scale; // přes celý pohled (aspoň 15 m nad ±0)
	if ( !raw.empty() )
	{
		auto toV = [&]( double d ) { return top - ( dMax - d ); };
		m_viewRef.reserve( raw.size() );
		// část před rovinou (odříznutá řezem) tlumeně
		auto dim = []( const ccColor::Rgb& c ) { return ccColor::Rgb( static_cast<unsigned char>( c.r * 0.45 ), static_cast<unsigned char>( c.g * 0.45 ), static_cast<unsigned char>( c.b * 0.45 ) ); };
		const double eps0 = 1e-9;
		for ( const Raw& r : raw )
		{
			const CCVector2d A( r.u0, toV( r.d0 ) );
			const CCVector2d B( r.u1, toV( r.d1 ) );
			const bool fa = r.d0 > dPlane + eps0;
			const bool fb = r.d1 > dPlane + eps0;
			if ( fa == fb )
			{
				m_viewRef.push_back( { A, B, fa ? dim( r.c ) : r.c } );
				continue;
			}
			const double t = ( dPlane - r.d0 ) / ( r.d1 - r.d0 );
			const CCVector2d M = A + ( B - A ) * t;
			m_viewRef.push_back( { A, M, fa ? dim( r.c ) : r.c } );
			m_viewRef.push_back( { M, B, fb ? dim( r.c ) : r.c } );
		}
		// čára, kudy vede řez / pohled (čárkovaně, oranžově)
		if ( dPlane < dMax - 1e-6 * m_scale )
		{
			double u0 = 1e300;
			double u1 = -1e300;
			for ( const Raw& r : raw )
			{
				u0 = std::min( { u0, r.u0, r.u1 } );
				u1 = std::max( { u1, r.u0, r.u1 } );
			}
			u0 -= 1.0 * m_scale;
			u1 += 1.0 * m_scale;
			const double vc = toV( dPlane );
			const double dash = 0.4 * m_scale;
			const double gap = 0.2 * m_scale;
			for ( double u = u0; u < u1; u += dash + gap )
			{
				m_viewRef.push_back( { CCVector2d( u, vc ), CCVector2d( std::min( u + dash, u1 ), vc ), ccColor::Rgb( 255, 140, 0 ) } );
			}
		}
		struct GuideCand
		{
			double u, v;
			ccColor::Rgb c;
		};
		std::vector<GuideCand> us; // (u, v začátku, barva hladiny)
		const ccColor::Rgb guideDefault( 0, 175, 190 );
		const double eps = 0.02 * m_scale;
		// (b) vrcholy za rovinou, viditelné ve směru pohledu: paprsek z vrcholu k rovině nenarazí na jinou čáru
		if ( m_viewRefGuideMode == 1 || m_viewRefGuideMode == 3 )
		{
			struct Vt
			{
				double first, second;
				ccColor::Rgb c;
			};
			std::vector<Vt> verts;
			for ( const Raw& r : raw )
			{
				if ( r.arc || r.noGuide )
				{
					continue; // oblouky (dveře) – ze zalomení oblouku vodicí čáry ne
				}
				verts.push_back( { r.u0, r.d0, r.c } );
				verts.push_back( { r.u1, r.d1, r.c } );
			}
			std::vector<const Raw*> walls;
			for ( const Raw& r : raw )
			{
				if ( r.wall && m_guideRoomOnly ) // bez „jen místnost“ nic nezakrývá
				{
					walls.push_back( &r );
				}
			}
			std::sort( verts.begin(), verts.end(), []( const Vt& a, const Vt& b ) { return a.first < b.first || ( a.first == b.first && a.second < b.second ); } );
			verts.erase( std::unique( verts.begin(), verts.end(), [&]( const Vt& a, const Vt& b )
			                          { return std::abs( a.first - b.first ) < 1e-6 * m_scale && std::abs( a.second - b.second ) < 1e-6 * m_scale; } ),
			             verts.end() );
			for ( const auto& vt : verts )
			{
				if ( vt.second > dPlane + eps || vt.second < dPlane - m_guideDepth * m_scale )
				{
					continue; // před rovinou (odříznuté) nebo dál, než je nastavená hloubka
				}
				bool hidden = false;
				for ( const Raw* rp : walls ) // zakrývají jen zdi – ostatní čáry (podlahy, nábytek…) jsou vidět, ale pohled nezastaví
				{
					const Raw& r = *rp;
					const double uLo = std::min( r.u0, r.u1 );
					const double uHi = std::max( r.u0, r.u1 );
					if ( vt.first < uLo - 1e-9 || vt.first > uHi + 1e-9 )
					{
						continue;
					}
					double dAt;
					if ( uHi - uLo < 1e-9 )
					{
						dAt = std::max( r.d0, r.d1 ); // úsečka kolmo k pohledu (ostění): její bližší konec
						dAt = std::min( dAt, dPlane );
					}
					else
					{
						const double t = ( vt.first - r.u0 ) / ( r.u1 - r.u0 );
						dAt = r.d0 + t * ( r.d1 - r.d0 );
					}
					if ( dAt > vt.second + eps && dAt < dPlane - 1e-9 )
					{
						hidden = true;
						break;
					}
				}
				if ( !hidden )
				{
					us.push_back( { vt.first, toV( vt.second ), m_viewRefColor ? vt.c : guideDefault } );
				}
			}
		}
		// (a) průsečíky roviny řezu s čarami půdorysu
		if ( m_viewRefGuideMode == 2 || m_viewRefGuideMode == 3 )
		{
			for ( const Raw& r : raw )
			{
				if ( r.arc || r.noGuide )
				{
					continue;
				}
				const double s0 = r.d0 - dPlane;
				const double s1 = r.d1 - dPlane;
				if ( ( s0 < 0 && s1 > 0 ) || ( s0 > 0 && s1 < 0 ) || s0 == 0.0 || s1 == 0.0 )
				{
					if ( std::abs( s1 - s0 ) < 1e-12 )
					{
						continue; // čára v rovině
					}
					const double t = s0 / ( s0 - s1 );
					us.push_back( { r.u0 + t * ( r.u1 - r.u0 ), toV( dPlane ), m_viewRefColor ? r.c : guideDefault } );
				}
			}
		}
		std::sort( us.begin(), us.end(), []( const GuideCand& a, const GuideCand& b ) { return a.u < b.u; } );
		m_viewRefGuideCol.clear();
		for ( const GuideCand& g : us )
		{
			if ( m_viewRefGuideU.empty() || g.u - m_viewRefGuideU.back().x > 0.005 * m_scale )
			{
				m_viewRefGuideU.emplace_back( g.u, g.v );
				m_viewRefGuideCol.push_back( g.c );
			}
			else if ( g.v > m_viewRefGuideU.back().y )
			{
				m_viewRefGuideU.back().y = g.v; // z nejbližšího bodu k rovině (i jeho barva)
				m_viewRefGuideCol.back() = g.c;
			}
		}
	}

	// reference jiného pohledu / řezu
	if ( !ref2Polys.empty() && m_hasRef2Frame )
	{
		const DrawFrame& rf = m_ref2Frame;
		const bool project = ( m_curKind == 0 && m_ref2Kind == 1 ); // řez ← pohled: promítnout v dosahu řezu
		const ccColor::Rgb col( 120, 120, 200 );
		const ccColor::Rgb colDim( 60, 60, 100 );
		if ( project )
		{
			// skutečná poloha čar referenčního pohledu (rovina s posunem), promítnutí do roviny řezu;
			// jen za rovinou řezu ve směru pohledu a bez zdi půdorysu mezi bodem a rovinou (jen místnost, kterou řez prochází)
			const CCVector3d dv( -m_frame.N.x, -m_frame.N.y, 0.0 );
			auto visible = [&]( const CCVector3d& P ) -> bool
			{
				const double depth = ( P - m_frame.O ).dot( dv ) - ( -dPlane ); // > 0 = za rovinou
				if ( depth < -0.05 * m_scale )
				{
					return false;
				}
				if ( raw.empty() )
				{
					return true;
				}
				// půdorys: úsečka od bodu k rovině řezu (proti směru pohledu); zdi do 1 m od bodu (stěna s oknem) se nepočítají
				const CCVector2d Q( P.x, P.y );
				const CCVector2d D( -dv.x, -dv.y );
				const CCVector2d Q1 = Q + D * depth;
				// první zeď od bodu (fasáda s oknem, tloušťka do 1 m) se nepočítá; další zeď = jiná místnost
				std::vector<double> hits;
				for ( const Raw& r : raw )
				{
					if ( !r.wall )
					{
						continue; // zakrývají jen zdi
					}
					CCVector2d I;
					if ( !lineIntersection( Q, Q1, r.a, r.b, I ) )
					{
						continue;
					}
					const double t1 = paramOn( Q, Q1, I );
					const double t2 = paramOn( r.a, r.b, I );
					if ( t1 < 0.0 || t1 > 1.0 || t2 < 0.0 || t2 > 1.0 )
					{
						continue;
					}
					hits.push_back( dist( Q, I ) );
				}
				if ( hits.empty() )
				{
					return true;
				}
				const double first = *std::min_element( hits.begin(), hits.end() );
				for ( double h : hits )
				{
					if ( h > first + 1.0 * m_scale )
					{
						return false;
					}
				}
				return true;
			};
			for ( ccPolyline* poly : ref2Polys )
			{
				const unsigned n = poly->size();
				const int cat = poly->getMetaData( Drawing::MetaCategory ).toInt();
				const bool hid = poly->getMetaData( Drawing::MetaHidden ).toBool();
				for ( unsigned k = 0; k + 1 < n; ++k )
				{
					const CCVector3d A = CCVector3d::fromArray( poly->getPoint( k )->u ) - rf.N * rf.back;
					const CCVector3d B = CCVector3d::fromArray( poly->getPoint( k + 1 )->u ) - rf.N * rf.back;
					// mimo dosah (před řezem nebo za zdí) se kreslí také, jen tlumeně – kvůli převzetí čar
					const bool vis = visible( A ) && visible( B );
					m_viewRef2.push_back( { m_frame.toUV( A ), m_frame.toUV( B ), vis ? col : colDim, cat, hid, poly } );
				}
			}
		}
		else
		{
			// vedle pohledu: stejné výšky (±0,000); reference na stranu společného rohu, vodorovné vodicí čáry
			// jen z pásu u společného kraje reference, vedené k aktuálnímu výkresu
			double uMinR = 1e300;
			double uMaxR = -1e300;
			for ( ccPolyline* poly : ref2Polys )
			{
				for ( unsigned k = 0; k < poly->size(); ++k )
				{
					const double u = rf.toUV( CCVector3d::fromArray( poly->getPoint( k )->u ) ).x;
					uMinR = std::min( uMinR, u );
					uMaxR = std::max( uMaxR, u );
				}
			}
			// společný roh = průsečík čar obou výkresů v půdorysu
			bool commonLeft = true; // společný kraj reference je její levý (u min) → reference vpravo od výkresu
			{
				const CCVector2d O1( m_frame.O.x, m_frame.O.y );
				const CCVector2d U1( m_frame.U.x, m_frame.U.y );
				const CCVector2d O2( rf.O.x, rf.O.y );
				const CCVector2d U2( rf.U.x, rf.U.y );
				CCVector2d C;
				if ( std::abs( U1.x * U2.y - U1.y * U2.x ) > 1e-3 && lineIntersection( O1, O1 + U1, O2, O2 + U2, C ) )
				{
					const double uc = ( C - O2 ).dot( U2 );
					commonLeft = std::abs( uc - uMinR ) <= std::abs( uc - uMaxR );
				}
			}
			if ( m_ref2Side == 1 )
			{
				commonLeft = true; // ručně: reference vpravo od pohledu
			}
			else if ( m_ref2Side == 2 )
			{
				commonLeft = false; // ručně: reference vlevo od pohledu
			}
			// posun bez omezení – reference jde přisunout k pohledu, přes něj i za něj
			const double gapU = ( 3.0 + m_ref2Shift ) * m_scale;
			const double du = commonLeft ? ( uMaxView + gapU - uMinR ) : ( uMinView - gapU - uMaxR );
			const double edge = commonLeft ? uMinR : uMaxR; // společný kraj (souřadnice reference)
			const double band = m_ref2Band * m_scale;
			std::vector<std::pair<double, double>> vs; // (v, u vrcholu po posunu)
			for ( ccPolyline* poly : ref2Polys )
			{
				const unsigned n = poly->size();
				const int cat = poly->getMetaData( Drawing::MetaCategory ).toInt();
				const bool hid = poly->getMetaData( Drawing::MetaHidden ).toBool();
				for ( unsigned k = 0; k + 1 < n; ++k )
				{
					CCVector2d a = rf.toUV( CCVector3d::fromArray( poly->getPoint( k )->u ) );
					CCVector2d b = rf.toUV( CCVector3d::fromArray( poly->getPoint( k + 1 )->u ) );
					for ( const CCVector2d& P : { a, b } )
					{
						if ( std::abs( P.x - edge ) <= band && !m_guideOff.count( cat ) )
						{
							vs.emplace_back( P.y, P.x + du );
						}
					}
					a.x += du;
					b.x += du;
					m_viewRef2.push_back( { a, b, col, cat, hid, poly } );
				}
			}
			if ( m_ref2HGuides && band > 0.0 )
			{
				std::sort( vs.begin(), vs.end() );
				const double uFar = commonLeft ? uMinView - 1.0 * m_scale : uMaxView + 1.0 * m_scale;
				for ( const auto& p : vs )
				{
					if ( !m_viewRefHGuides.empty() && p.first - m_viewRefHGuides.back().v <= 0.01 * m_scale )
					{
						// stejná výška: od bodu nejblíž výkresu
						HGuide& h = m_viewRefHGuides.back();
						if ( commonLeft )
							h.u1 = std::min( h.u1, p.second );
						else
							h.u0 = std::max( h.u0, p.second );
						continue;
					}
					m_viewRefHGuides.push_back( commonLeft ? HGuide{ p.first, uFar, p.second } : HGuide{ p.first, p.second, uFar } );
				}
			}
		}
	}
	// podlahy a stropy místností z popisů (čárkovaně; převzít jdou do aktuální hladiny)
	// + parapety (modře) a nadpraží (fialově) oken a dveří, kterými řez prochází
	for ( const RoomLevel& r : m_roomLevels )
	{
		const ccColor::Rgb cF = r.opening ? ccColor::Rgb( 40, 160, 255 ) : ccColor::Rgb( 0, 190, 90 );
		const ccColor::Rgb cC = r.lintel ? ccColor::Rgb( 170, 110, 40 ) : r.opening ? ccColor::Rgb( 200, 90, 230 ) : ccColor::Rgb( 230, 130, 0 );
		if ( r.hasFloor )
		{
			m_viewRef2.push_back( { CCVector2d( r.u0, r.vFloor ), CCVector2d( r.u1, r.vFloor ), cF, -1, false, r.src, true } );
		}
		if ( r.hasCeil )
		{
			m_viewRef2.push_back( { CCVector2d( r.u0, r.vCeil ), CCVector2d( r.u1, r.vCeil ), cC, -1, false, r.src, true } );
		}
	}
	refreshLayer();
}

void DrawTool::setRoomLevels( const std::vector<RoomLevel>& levels )
{
	m_roomLevels = levels;
	rebuildViewRef();
	redraw3D();
}

void DrawTool::setViewReference2( int viewId, const DrawFrame& refFrame, int refKind, int curKind, double sideShiftM, bool hGuides, double bandM )
{
	m_ref2HGuides = hGuides;
	m_ref2Band = bandM;
	if ( viewId != m_ref2View )
	{
		m_refSel.clear();
	}
	m_ref2View = viewId;
	m_ref2Frame = refFrame;
	m_hasRef2Frame = viewId > 0;
	m_ref2Kind = refKind;
	m_curKind = curKind;
	m_ref2Shift = sideShiftM;
	rebuildViewRef();
	redraw3D();
}

ccPolyline* DrawTool::refPick( const QPoint& pos ) const
{
	CCVector2d P;
	if ( !screenToLocal( pos, P ) )
	{
		return nullptr;
	}
	double best = PickPixels * pixelSize();
	ccPolyline* out = nullptr;
	for ( const ViewRef2Seg& s : m_viewRef2 )
	{
		const CCVector2d d = s.b - s.a;
		const double L2 = d.dot( d );
		double t = L2 > 0 ? ( P - s.a ).dot( d ) / L2 : 0.0;
		t = std::max( 0.0, std::min( 1.0, t ) );
		const double dd = dist( P, s.a + d * t );
		if ( dd < best )
		{
			best = dd;
			out = s.src;
		}
	}
	return out;
}

void DrawTool::refWindow( const QPoint& a, const QPoint& b, bool ctrl )
{
	// jako Výběr: zleva doprava = celé uvnitř, zprava doleva = křížem
	CCVector2d c0;
	CCVector2d c1;
	if ( !screenToLocal( a, c0 ) || !screenToLocal( b, c1 ) )
	{
		return;
	}
	const bool inside = b.x() >= a.x();
	const double x0 = std::min( c0.x, c1.x );
	const double x1 = std::max( c0.x, c1.x );
	const double y0 = std::min( c0.y, c1.y );
	const double y1 = std::max( c0.y, c1.y );
	auto in = [&]( const CCVector2d& P ) { return P.x >= x0 && P.x <= x1 && P.y >= y0 && P.y <= y1; };
	auto crosses = [&]( const CCVector2d& A, const CCVector2d& B )
	{
		if ( in( A ) || in( B ) )
		{
			return true;
		}
		const CCVector2d R[4] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
		for ( int i = 0; i < 4; ++i )
		{
			CCVector2d I;
			if ( lineIntersection( A, B, R[i], R[( i + 1 ) % 4], I ) )
			{
				const double t1 = paramOn( A, B, I );
				const double t2 = paramOn( R[i], R[( i + 1 ) % 4], I );
				if ( t1 >= 0.0 && t1 <= 1.0 && t2 >= 0.0 && t2 <= 1.0 )
				{
					return true;
				}
			}
		}
		return false;
	};
	std::vector<ccPolyline*> order;
	std::vector<std::pair<bool, bool>> state; // (vše uvnitř, něco zasaženo)
	for ( const ViewRef2Seg& s : m_viewRef2 )
	{
		size_t i = std::find( order.begin(), order.end(), s.src ) - order.begin();
		if ( i == order.size() )
		{
			order.push_back( s.src );
			state.push_back( { true, false } );
		}
		const bool allIn = in( s.a ) && in( s.b );
		state[i].first = state[i].first && allIn;
		state[i].second = state[i].second || crosses( s.a, s.b );
	}
	if ( !ctrl )
	{
		m_refSel.clear();
	}
	for ( size_t i = 0; i < order.size(); ++i )
	{
		const bool hit = inside ? state[i].first : state[i].second;
		if ( hit && std::find( m_refSel.begin(), m_refSel.end(), order[i] ) == m_refSel.end() )
		{
			m_refSel.push_back( order[i] );
		}
	}
}

void DrawTool::copyRefSelection()
{
	// vybrané čáry reference → nové čáry v aktuálním výkresu na stejném místě (hladina a zakrytí ze zdroje)
	UndoItem undo;
	int n = 0;
	for ( ccPolyline* src : m_refSel )
	{
		std::vector<CCVector2d> pts;
		int cat = 0;
		bool hid = false;
		for ( const ViewRef2Seg& s : m_viewRef2 )
		{
			if ( s.src != src )
			{
				continue;
			}
			cat = s.cat < 0 ? m_category : s.cat; // podlaha / strop místnosti → aktuální hladina
			hid = s.cat < 0 ? m_hidden : s.hidden;
			if ( pts.empty() || dist( pts.back(), s.a ) > 1e-9 )
			{
				if ( pts.size() >= 2 )
				{
					// přerušená lomená čára (část mimo dosah) → samostatné kusy
					if ( addPolyline( pts, cat, hid, false, &undo ) )
						++n;
					pts.clear();
				}
				else
				{
					pts.clear();
				}
				pts.push_back( s.a );
			}
			pts.push_back( s.b );
		}
		if ( pts.size() >= 2 && addPolyline( pts, cat, hid, false, &undo ) )
		{
			++n;
		}
	}
	if ( n > 0 )
	{
		pushUndo( std::move( undo ) );
	}
	m_flash = n > 0 ? QStringLiteral( "Převzato z reference: %1 čar" ).arg( n ) : QStringLiteral( "Nic nevybráno – klikněte na čáry reference nebo táhněte obdélník" );
	m_refSel.clear();
	refreshLayer();
	redraw2D();
}

void DrawTool::copyFromReference( const CCVector2d& c0, const CCVector2d& c1 )
{
	// úseky reference pohledu celé uvnitř obdélníku → nové čáry ve výkresu (stejná hladina a zakrytí)
	const double x0 = std::min( c0.x, c1.x );
	const double x1 = std::max( c0.x, c1.x );
	const double y0 = std::min( c0.y, c1.y );
	const double y1 = std::max( c0.y, c1.y );
	auto in = [&]( const CCVector2d& P ) { return P.x >= x0 && P.x <= x1 && P.y >= y0 && P.y <= y1; };
	UndoItem undo;
	int n = 0;
	for ( const ViewRef2Seg& s : m_viewRef2 )
	{
		if ( in( s.a ) && in( s.b ) && dist( s.a, s.b ) > 1e-9 )
		{
			if ( addPolyline( { s.a, s.b }, s.cat < 0 ? m_category : s.cat, s.cat < 0 ? m_hidden : s.hidden, false, &undo ) )
			{
				++n;
			}
		}
	}
	if ( n > 0 )
	{
		pushUndo( std::move( undo ) );
	}
	m_flash = n > 0 ? QStringLiteral( "Převzato z reference: %1 čar" ).arg( n ) : QStringLiteral( "V obdélníku není žádná čára reference pohledu" );
	redraw2D();
}

void zoomAtCursor( ccGLWindowInterface* win, const QPoint& pos, float wheelDeltaDeg )
{
	if ( !win )
	{
		return;
	}
	ccGLCameraParameters cam;
	win->getGLCameraParameters( cam );
	const QPointF g = win->toCornerGLCoordinates( pos.x(), pos.y() );
	// hloubka středu otáčení (v pravoúhlém pohledu na ní nezáleží)
	double depth = 0.5;
	CCVector3d Sp;
	if ( cam.project( win->getViewportParameters().getPivotPoint(), Sp ) && Sp.z > 0.0 && Sp.z < 1.0 )
	{
		depth = Sp.z;
	}
	CCVector3d P;
	const bool ok = cam.unproject( CCVector3d( g.x(), g.y(), depth ), P );
	// rychlost: násobek přiblížení na jeden zub kolečka (15°), nastavitelné
	const double step = std::max( 1.02, std::min( 3.0, QSettings().value( QStringLiteral( "qRezy/zoomStep" ), 1.25 ).toDouble() ) );
	const ccViewportParameters& vp = win->getViewportParameters();
	if ( !vp.perspectiveView )
	{
		const double fd = vp.getFocalDistance();
		const double f = std::pow( step, wheelDeltaDeg / 15.0 );
		CCVector3d v( 0.0, 0.0, -( fd - fd / f ) );
		win->moveCamera( v );
	}
	else
	{
		// perspektiva: CC krok × poměr k jeho výchozím ~5 %
		win->onWheelEvent( static_cast<float>( wheelDeltaDeg * ( step - 1.0 ) / 0.05 ) );
	}
	if ( !ok )
	{
		return;
	}
	win->getGLCameraParameters( cam );
	CCVector3d S;
	if ( !cam.project( P, S ) )
	{
		return;
	}
	// posun, aby bod P byl zase pod kurzorem
	const double dpr = win->getDevicePixelRatio();
	const double dx = ( g.x() - S.x ) / dpr;
	const double dy = -( g.y() - S.y ) / dpr;
	const double px = win->computeActualPixelSize() * dpr;
	CCVector3d u( dx * px, -dy * px, 0.0 );
	if ( win->getViewportParameters().objectCenteredView )
	{
		u = -u;
	}
	win->moveCamera( u );
	win->redraw();
}

void DrawTool::setShowPoints( bool on )
{
	m_showPoints = on;
	redraw2D();
}

void DrawTool::setShowHeights( bool on, int fmt )
{
	m_showHeights = on;
	m_heightFmt = fmt;
	QSettings st;
	st.setValue( QStringLiteral( "qRezy/ptHeights" ), on );
	st.setValue( QStringLiteral( "qRezy/ptHeightFmt" ), fmt );
	redraw2D();
}

void DrawTool::setPinVisible( bool on )
{
	m_pinVisible = on;
	refreshLayer();
	redraw2D();
}

void DrawTool::setShowCodes( bool on )
{
	m_showCodes = on;
	redraw2D();
}

std::vector<DrawTool::VisPoint> DrawTool::visiblePoints() const
{
	if ( !m_showPoints )
	{
		return {};
	}
	return framePoints( m_frame );
}

std::vector<std::pair<CCVector3d, QString>> DrawTool::pointsInFrame( const DrawFrame& f ) const
{
	std::vector<std::pair<CCVector3d, QString>> out;
	if ( f.plan )
	{
		return out;
	}
	std::vector<CCVector3d> local;
	const std::vector<VisPoint> vps = framePoints( f, &local );
	for ( size_t i = 0; i < vps.size(); ++i )
	{
		out.push_back( { local[i], vps[i].name } );
	}
	return out;
}

std::vector<DrawTool::VisPoint> DrawTool::framePoints( const DrawFrame& frame, std::vector<CCVector3d>* local ) const
{
	std::vector<VisPoint> out;
	ccHObject* group = const_cast<DrawTool*>( this )->drawingGroup( false );
	if ( !group )
	{
		return out;
	}
	for ( unsigned i = 0; i < group->getChildrenNumber(); ++i )
	{
		ccHObject* ch = group->getChild( i );
		if ( !ch->isA( CC_TYPES::POINT_CLOUD ) || !ch->hasMetaData( "qRezy.points" ) || !ch->isEnabled() )
		{
			continue;
		}
		auto* pc = static_cast<ccPointCloud*>( ch );
		const QStringList names = pc->getMetaData( "qRezy.names" ).toStringList();
		const QStringList codes = pc->getMetaData( "qRezy.codes" ).toStringList();
		const QString hasZ = pc->getMetaData( "qRezy.hasZ" ).toString();
		for ( unsigned k = 0; k < pc->size(); ++k )
		{
			const CCVector3d P = CCVector3d::fromArray( pc->getPoint( k )->u );
			const bool z = ( static_cast<int>( k ) < hasZ.size() ) && hasZ[static_cast<int>( k )] == QChar( '1' );
			if ( !frame.plan )
			{
				// řez / pohled: jen body s výškou v dosahu roviny (sklopí se do ní)
				if ( !z )
				{
					continue;
				}
				const double sN = ( P - frame.O ).dot( frame.N );
				if ( sN < frame.ptMin || sN > frame.ptMax )
				{
					continue;
				}
			}
			if ( local )
			{
				local->push_back( P );
			}
			VisPoint vp;
			vp.uv = frame.toUV( P );
			vp.name = ( static_cast<int>( k ) < names.size() ) ? names[static_cast<int>( k )] : QString();
			vp.code = ( static_cast<int>( k ) < codes.size() ) ? codes[static_cast<int>( k )] : QString();
			vp.hasZ = z;
			vp.zLocal = P.z;
			out.push_back( vp );
		}
	}
	return out;
}

void DrawTool::emitSelCategory()
{
	// hladina výběru (jednotná / smíšená); bez výběru aktuální hladina kreslení
	int cat = m_category;
	bool first = true;
	ccHObject* group = m_selSet.empty() ? nullptr : drawingGroup( false );
	const std::set<ccPolyline*> sel( m_selSet.begin(), m_selSet.end() );
	const unsigned nCh = group ? group->getChildrenNumber() : 0;
	for ( unsigned i = 0; i < nCh; ++i )
	{
		ccHObject* o = group->getChild( i );
		if ( !o || !o->isA( CC_TYPES::POLY_LINE ) )
		{
			continue;
		}
		ccPolyline* p = static_cast<ccPolyline*>( o );
		int c0;
		bool h0;
		if ( !sel.count( p ) || !lineAttrs( p, c0, h0 ) )
		{
			continue;
		}
		if ( first )
		{
			cat = c0;
			first = false;
		}
		else if ( c0 != cat )
		{
			cat = INT_MIN;
			break;
		}
	}
	if ( cat != m_lastSelCat )
	{
		m_lastSelCat = cat;
		Q_EMIT selectionCategoryChanged( cat );
	}
}

void DrawTool::refreshLayer()
{
	++m_drawVersion; // přichytávání: seznam úseček a bodů znovu
	parkLines();
	PerfScope perf_( "refreshLayer" );
	if ( !m_layer )
	{
		return;
	}
	emitSelCategory();
	m_layer->items.clear();
	// půdorys jako reference v pohledu (pod kresbou pohledu) a vodicí čáry
	if ( !m_frame.plan && !m_viewRef.empty() )
	{
		std::vector<RezLayer::Item> byColor;
		for ( const ViewRefSeg& s : m_viewRef )
		{
			auto it = std::find_if( byColor.begin(), byColor.end(), [&]( const RezLayer::Item& x )
			                        { return x.color.r == s.color.r && x.color.g == s.color.g && x.color.b == s.color.b; } );
			if ( it == byColor.end() )
			{
				RezLayer::Item ni;
				ni.color = s.color;
				ni.lineWidth = 1.0f;
				byColor.push_back( ni );
				it = byColor.end() - 1;
			}
			it->segs.push_back( m_frame.to3D( s.a ) );
			it->segs.push_back( m_frame.to3D( s.b ) );
		}
		if ( !byColor.empty() )
		{
			byColor.front().P = byColor.front().segs.front();
		}
		for ( RezLayer::Item& it : byColor )
		{
			it.P = it.segs.front();
			m_layer->items.push_back( std::move( it ) );
		}
		if ( !m_viewRefGuideU.empty() )
		{
			// po barvách (barva hladiny, ze které čára vede, nebo tyrkysová)
			std::vector<RezLayer::Item> gs;
			for ( size_t k = 0; k < m_viewRefGuideU.size(); ++k )
			{
				const CCVector2d& gu = m_viewRefGuideU[k];
				const ccColor::Rgb c = k < m_viewRefGuideCol.size() ? m_viewRefGuideCol[k] : ccColor::Rgb( 0, 175, 190 );
				auto it = std::find_if( gs.begin(), gs.end(), [&]( const RezLayer::Item& x ) { return x.color.r == c.r && x.color.g == c.g && x.color.b == c.b; } );
				if ( it == gs.end() )
				{
					RezLayer::Item ni;
					ni.color = c;
					ni.lineWidth = 1.0f;
					gs.push_back( ni );
					it = gs.end() - 1;
				}
				it->segs.push_back( m_frame.to3D( gu ) ); // od bodu v promítnutém půdorysu
				it->segs.push_back( m_frame.to3D( CCVector2d( gu.x, m_viewRefGuideTop ) ) );
			}
			for ( RezLayer::Item& g : gs )
			{
				g.P = g.segs.front();
				m_layer->items.push_back( std::move( g ) );
			}
		}
	}
	// reference jiného pohledu / řezu a vodorovné vodicí čáry
	if ( !m_frame.plan && !m_viewRef2.empty() )
	{
		// po barvách (v dosahu / tlumeně mimo dosah)
		std::vector<RezLayer::Item> byCol;
		for ( const ViewRef2Seg& s : m_viewRef2 )
		{
			RezLayer::Item* it = nullptr;
			for ( RezLayer::Item& x : byCol )
			{
				if ( x.color.r == s.color.r && x.color.g == s.color.g && x.color.b == s.color.b )
				{
					it = &x;
					break;
				}
			}
			if ( !it )
			{
				byCol.emplace_back();
				it = &byCol.back();
				it->color = s.color;
				it->lineWidth = 1.0f;
			}
			if ( s.dash )
			{
				// čárkovaně: 0,15 m čára, 0,08 m mezera
				const double L = dist( s.a, s.b );
				const CCVector2d d = L > 1e-12 ? ( s.b - s.a ) / L : CCVector2d( 1, 0 );
				for ( double t = 0.0; t < L; t += 0.23 * m_scale )
				{
					it->segs.push_back( m_frame.to3D( s.a + d * t ) );
					it->segs.push_back( m_frame.to3D( s.a + d * std::min( L, t + 0.15 * m_scale ) ) );
				}
				continue;
			}
			it->segs.push_back( m_frame.to3D( s.a ) );
			it->segs.push_back( m_frame.to3D( s.b ) );
		}
		// popisky podlah a stropů (číslo místnosti)
		for ( const RoomLevel& r : m_roomLevels )
		{
			RezLayer::Item ti;
			const double v = r.opening ? r.vCeil : r.vFloor; // otvor: popis nad nadpražím
			ti.P = m_frame.to3D( CCVector2d( std::min( r.u0, r.u1 ) + ( r.opening ? 0.0 : 0.1 * m_scale ), v + 0.05 * m_scale ) );
			ti.up = m_frame.V;
			ti.dir = m_frame.U;
			ti.height = ( r.opening ? 0.08 : 0.1 ) * m_scale;
			ti.text = r.label;
			ti.color = r.lintel ? ccColor::Rgb( 170, 110, 40 ) : r.opening ? ccColor::Rgb( 200, 90, 230 ) : ccColor::Rgb( 0, 190, 90 );
			byCol.push_back( ti );
		}
		for ( RezLayer::Item& r : byCol )
		{
			if ( !r.segs.empty() )
			{
				r.P = r.segs.front();
			}
			m_layer->items.push_back( std::move( r ) );
		}
		if ( !m_refSel.empty() )
		{
			RezLayer::Item h;
			h.color = ccColor::Rgb( 255, 220, 0 );
			h.lineWidth = 2.5f;
			for ( const ViewRef2Seg& s : m_viewRef2 )
			{
				if ( std::find( m_refSel.begin(), m_refSel.end(), s.src ) != m_refSel.end() )
				{
					h.segs.push_back( m_frame.to3D( s.a ) );
					h.segs.push_back( m_frame.to3D( s.b ) );
				}
			}
			if ( !h.segs.empty() )
			{
				h.P = h.segs.front();
				m_layer->items.push_back( std::move( h ) );
			}
		}
		if ( !m_viewRefHGuides.empty() )
		{
			RezLayer::Item g;
			g.color = ccColor::Rgb( 0, 175, 190 );
			g.lineWidth = 1.0f;
			for ( const HGuide& h : m_viewRefHGuides )
			{
				g.segs.push_back( m_frame.to3D( CCVector2d( h.u0, h.v ) ) );
				g.segs.push_back( m_frame.to3D( CCVector2d( h.u1, h.v ) ) );
			}
			g.P = g.segs.front();
			m_layer->items.push_back( std::move( g ) );
		}
	}
	// značky řezů a pohledů ve všech půdorysech
	if ( m_frame.plan )
	{
		const SectionMarks sm = sectionMarks();
		if ( !sm.segs.empty() )
		{
			RezLayer::Item g;
			g.color = ccColor::Rgb( 165, 165, 0 );
			for ( const auto& sg : sm.segs )
			{
				g.segs.push_back( m_frame.to3D( sg.first ) );
				g.segs.push_back( m_frame.to3D( sg.second ) );
			}
			g.P = g.segs.front();
			m_layer->items.push_back( std::move( g ) );
		}
		for ( const SectionMarks::Text& t : sm.texts )
		{
			RezLayer::Item it;
			it.P = m_frame.to3D( t.origin );
			it.up = m_frame.V;
			it.dir = m_frame.U; // jako v DGN (natočení 0)
			it.height = sm.textHeight;
			it.text = t.text;
			it.color = ccColor::Rgb( 200, 200, 60 );
			m_layer->items.push_back( std::move( it ) );
		}
	}
	if ( m_hasPin && m_pinVisible )
	{
		RezLayer::Item pi;
		pi.P = m_pin3;
		pi.pin = true;
		m_layer->items.push_back( pi );
	}
	// směr „nahoru“ na obrazovce (půdorys může být natočený)
	CCVector3d up = m_frame.V;
	if ( m_frame.plan )
	{
		const double a = viewAngle();
		up = CCVector3d( -std::sin( a ), std::cos( a ), 0.0 );
	}
	QSettings st;
	const QColor cm = st.value( QStringLiteral( "qRezy/ptColMarker" ), QColor( 255, 90, 255 ) ).value<QColor>();
	const QColor cn = st.value( QStringLiteral( "qRezy/ptColName" ), QColor( 255, 235, 0 ) ).value<QColor>();
	const QColor cc = st.value( QStringLiteral( "qRezy/ptColCode" ), QColor( 0, 230, 255 ) ).value<QColor>();
	const bool bkg = st.value( QStringLiteral( "qRezy/ptBkg" ), true ).toBool();
	const QColor ch3 = st.value( QStringLiteral( "qRezy/ptColHeight" ), QColor( 150, 255, 150 ) ).value<QColor>();
	for ( const VisPoint& vp : visiblePoints() )
	{
		RezLayer::Item it;
		it.P = m_frame.to3D( vp.uv );
		it.up = up;
		it.marker = true;
		it.markerColor = toRgb( cm );
		it.color = toRgb( cn );
		it.text = vp.name;
		if ( m_showCodes && !vp.code.isEmpty() )
		{
			it.text2 = vp.code;
			it.color2 = toRgb( cc );
		}
		if ( m_showHeights && vp.hasZ )
		{
			const double h = heightOf( CCVector3d( 0, 0, vp.zLocal ) );
			if ( m_heightFmt == 1 )
			{
				const double r = h - ( m_zeroProvider ? m_zeroProvider() : 0.0 );
				it.text3 = std::abs( r ) < 0.0005 ? QStringLiteral( "±0.000" ) : ( ( r > 0 ? QStringLiteral( "+" ) : QStringLiteral( "-" ) ) + QString::number( std::abs( r ), 'f', 3 ) );
			}
			else
			{
				it.text3 = QString::number( h, 'f', 3 );
			}
			it.color3 = toRgb( ch3 );
		}
		it.background = bkg;
		m_layer->items.push_back( it );
	}
	// texty aktuálního pohledu
	ccHObject* group = drawingGroup( false );
	if ( group )
	{
		const double h = QSettings().value( QStringLiteral( "qRezy/userTextHeight" ), 0.125 ).toDouble() * m_scale;
		for ( unsigned i = 0; i < group->getChildrenNumber(); ++i )
		{
			ccHObject* ch = group->getChild( i );
			if ( !ch->isA( CC_TYPES::POLY_LINE ) || !isText( ch ) )
			{
				continue;
			}
			const int view = ch->getMetaData( Drawing::MetaView ).toInt();
			auto* poly = static_cast<ccPolyline*>( ch );
			if ( view != m_frame.viewId || poly->size() == 0 || layerHidden( ch ) )
			{
				continue;
			}
			if ( isSymbol( poly ) )
			{
				const KotaGeom g = symGeom( poly );
				const ccColor::Rgb kc = ( ch == m_sel || isSelected( poly ) ) ? ccColor::Rgb( 255, 220, 0 ) : ccColor::Rgb( 0, 200, 200 );
				RezLayer::Item li;
				li.segs = g.segs;
				li.color = kc;
				m_layer->items.push_back( li );
				for ( int k = 0; k < g.texts.size(); ++k )
				{
					RezLayer::Item ti;
					ti.P = g.textPos[static_cast<size_t>( k )]; // levý dolní roh (RezLayer posune o výšku písma)
					ti.up = up;
					ti.dir = g.textDir;
					ti.height = g.textH;
					ti.text = g.texts[k];
					ti.color = kc;
					m_layer->items.push_back( ti );
				}
				continue;
			}
			RezLayer::Item it;
			it.P = CCVector3d::fromArray( poly->getPoint( 0 )->u ); // levý dolní roh jako v DGN
			if ( poly->hasMetaData( "qRezy.textAng" ) )
			{
				const double a = poly->getMetaData( "qRezy.textAng" ).toDouble();
				it.dir = m_frame.U * std::cos( a ) + m_frame.V * std::sin( a );
			}
			it.up = up;
			it.height = ch->hasMetaData( "qRezy.textHL" ) ? ch->getMetaData( "qRezy.textHL" ).toDouble() : h; // popis místnosti: skutečná výška
			it.text = ch->getMetaData( "qRezy.text" ).toString();
			it.color = ( ch == m_sel || isSelected( poly ) ) ? ccColor::Rgb( 255, 220, 0 ) : ccColor::Rgb( 255, 235, 140 );
			m_layer->items.push_back( it );
		}
	}
}

bool DrawTool::importPoints( const QString& path, QString& message )
{
	ccHObject* root = m_app ? m_app->dbRootObject() : nullptr;
	auto* cloud = root ? dynamic_cast<ccGenericPointCloud*>( root->find( m_cloudID ) ) : nullptr;
	if ( !cloud )
	{
		message = QStringLiteral( "Nejdřív vyberte mračno." );
		return false;
	}
	QFile f( path );
	if ( !f.open( QIODevice::ReadOnly | QIODevice::Text ) )
	{
		message = QStringLiteral( "Soubor nelze otevřít." );
		return false;
	}
	struct Rec
	{
		QString name;
		double a = 0;
		double b = 0;
		double z = 0;
		bool hasZ = false;
		QString code;
	};
	std::vector<Rec> recs;
	QTextStream ts( &f );
	ts.setCodec( "Windows-1250" );
	while ( !ts.atEnd() )
	{
		const QString line = ts.readLine().trimmed();
		if ( line.isEmpty() || line.startsWith( '#' ) )
		{
			continue;
		}
		QStringList tok = line.split( QRegularExpression( QStringLiteral( "[\\s;\\t]+" ) ), Qt::SkipEmptyParts );
		if ( tok.size() < 3 )
		{
			continue;
		}
		Rec r;
		r.name = tok[0];
		std::vector<double> nums;
		QStringList rest;
		for ( int i = 1; i < tok.size(); ++i )
		{
			bool ok = false;
			const double v = QString( tok[i] ).replace( ',', '.' ).toDouble( &ok );
			if ( ok && rest.isEmpty() && nums.size() < 3 )
			{
				nums.push_back( v );
			}
			else
			{
				rest << tok[i];
			}
		}
		if ( nums.size() < 2 )
		{
			continue;
		}
		r.a = nums[0];
		r.b = nums[1];
		if ( nums.size() >= 3 && std::abs( nums[2] ) > 1e-6 )
		{
			r.z = nums[2];
			r.hasZ = true;
		}
		r.code = rest.join( ' ' );
		recs.push_back( r );
	}
	if ( recs.empty() )
	{
		message = QStringLiteral( "V souboru nejsou body (očekává se: číslo Y X [Z] [kód])." );
		return false;
	}

	// orientace souřadnic S-JTSK v mračnu: (−Y, −X), (Y, X), …  – vybere se ta, kde body padnou do mračna
	const ccBBox bb = cloud->getOwnBB();
	const CCVector3d gmin = cloud->toGlobal3d( bb.minCorner() );
	const CCVector3d gmax = cloud->toGlobal3d( bb.maxCorner() );
	const double margin = 50.0;
	auto mapXY = [&]( int variant, const Rec& r ) -> CCVector2d
	{
		switch ( variant )
		{
		case 0:
			return CCVector2d( -r.a, -r.b );
		case 1:
			return CCVector2d( r.a, r.b );
		case 2:
			return CCVector2d( -r.b, -r.a );
		default:
			return CCVector2d( r.b, r.a );
		}
	};
	int best = 0;
	int bestCount = -1;
	for ( int v = 0; v < 4; ++v )
	{
		int count = 0;
		for ( const Rec& r : recs )
		{
			const CCVector2d P = mapXY( v, r );
			if ( P.x > gmin.x - margin && P.x < gmax.x + margin && P.y > gmin.y - margin && P.y < gmax.y + margin )
			{
				++count;
			}
		}
		if ( count > bestCount )
		{
			bestCount = count;
			best = v;
		}
	}

	ccHObject* group = drawingGroup( true );
	auto* pc = new ccPointCloud( QStringLiteral( "Body: " ) + QFileInfo( path ).fileName() );
	pc->reserve( static_cast<unsigned>( recs.size() ) );
	QStringList names;
	QStringList codes;
	QString hasZ;
	const double zMid = ( gmin.z + gmax.z ) / 2.0;
	for ( const Rec& r : recs )
	{
		const CCVector2d P = mapXY( best, r );
		const CCVector3d L = cloud->toLocal3d( CCVector3d( P.x, P.y, r.hasZ ? r.z : zMid ) );
		pc->addPoint( L.toFloat() );
		names << r.name;
		codes << r.code;
		hasZ += r.hasZ ? QChar( '1' ) : QChar( '0' );
	}
	pc->setGlobalShift( cloud->getGlobalShift() );
	pc->setGlobalScale( cloud->getGlobalScale() );
	pc->setMetaData( "qRezy.points", true );
	pc->setMetaData( "qRezy.names", names );
	pc->setMetaData( "qRezy.codes", codes );
	pc->setMetaData( "qRezy.hasZ", hasZ );
	pc->setVisible( false ); // kreslí je vrstva popisků
	pc->setEnabled( true );
	group->addChild( pc );
	m_app->addToDB( pc, false, false, false, false );

	const int noZ = static_cast<int>( hasZ.count( QChar( '0' ) ) );
	message = QStringLiteral( "Načteno %1 bodů" ).arg( recs.size() );
	if ( noZ > 0 )
	{
		message += QStringLiteral( " (%1 bez výšky – jen v půdorysu)" ).arg( noZ );
	}
	if ( bestCount < static_cast<int>( recs.size() ) / 2 )
	{
		message += QStringLiteral( ". POZOR: většina bodů leží mimo mračno – je mračno v S-JTSK?" );
	}
	m_showPoints = true;
	redraw2D();
	return true;
}

std::vector<DgnV7::Element> DrawTool::exportElements( const Drawing::SymbologyTable& table, const ExportMap& map, int textLevel, double textHeight ) const
{
	QTextCodec* codec = QTextCodec::codecForName( "Windows-1250" );
	std::vector<DgnV7::Element> out;
	// barva textů podle hladiny (jako v zakládacím seedu: KOTY 16 = 135, VYSKY 9 = 162); qRezy/textLevelColors „hladina=barva;…“
	QMap<int, int> textColors;
	for ( const QString& kv : QSettings().value( QStringLiteral( "qRezy/textLevelColors" ), QStringLiteral( "16=135;9=162" ) ).toString().split( ';', Qt::SkipEmptyParts ) )
	{
		const QStringList p = kv.split( '=' );
		if ( p.size() == 2 )
		{
			textColors.insert( p[0].trimmed().toInt(), p[1].trimmed().toInt() );
		}
	}
	ccHObject* group = const_cast<DrawTool*>( this )->drawingGroup( false );
	if ( !group )
	{
		return out;
	}
	for ( unsigned i = 0; i < group->getChildrenNumber(); ++i )
	{
		ccHObject* ch = group->getChild( i );
		if ( !ch->isA( CC_TYPES::POLY_LINE ) )
		{
			continue;
		}
		auto* poly = static_cast<ccPolyline*>( ch );
		if ( m_exportSkipImported && poly->hasMetaData( "qRezy.imported" ) )
		{
			continue; // jen doplněné prvky
		}
		const int view = poly->hasMetaData( Drawing::MetaView ) ? poly->getMetaData( Drawing::MetaView ).toInt() : 0;
		if ( view >= 0 && isDim( poly ) && poly->size() > 0 )
		{
			// délková kóta: čáry (vynášecí, kótovací, zarážky) a text v hladině kót
			const KotaGeom g = dimGeom( poly );
			DgnV7::Symbology ks;
			ks.level = m_kotaLevel;
			ks.color = m_kotaColor;
			for ( size_t k = 0; k + 1 < g.segs.size(); k += 2 )
			{
				DgnV7::Element e;
				e.sym = ks;
				DgnV7::Point2 a;
				DgnV7::Point2 b;
				if ( map( view, g.segs[k], a ) && map( view, g.segs[k + 1], b ) )
				{
					e.pts = { a, b };
					out.push_back( e );
				}
			}
			for ( int k = 0; k < g.texts.size(); ++k )
			{
				const CCVector3d& P = g.textPos[static_cast<size_t>( k )];
				DgnV7::Point2 TP;
				DgnV7::Point2 TD;
				if ( !map( view, P, TP ) || !map( view, P + g.textDir * g.textH, TD ) )
				{
					continue;
				}
				DgnV7::Element t;
				t.isText = true;
				t.sym = ks;
				t.textHeight = std::hypot( TD.x - TP.x, TD.y - TP.y ); // výška písma v jednotkách výkresu (mapování je bez zkreslení)
				t.textAngleDeg = std::atan2( TD.y - TP.y, TD.x - TP.x ) * 57.29577951308232;
				t.pts.push_back( TP );
				const QByteArray bytes = codec ? codec->fromUnicode( g.texts[k] ) : g.texts[k].toLatin1();
				t.text = std::string( bytes.constData(), static_cast<size_t>( bytes.size() ) );
				out.push_back( t );
			}
			continue;
		}
		if ( view >= 0 && isKota( poly ) && poly->size() > 0 )
		{
			const KotaGeom g = kotaGeom( poly );
			DgnV7::Symbology ks;
			ks.level = m_kotaLevel;
			ks.color = m_kotaColor;
			bool ok = true;
			std::vector<DgnV7::Point2> P2( g.segs.size() );
			for ( size_t k = 0; k < g.segs.size() && ok; ++k )
			{
				ok = map( view, g.segs[k], P2[k] );
			}
			if ( !ok )
			{
				continue;
			}
			// základní čára, šipka (lomená), svislice s poličkou (lomená)
			DgnV7::Element base;
			base.sym = ks;
			base.pts = { P2[0], P2[1] };
			out.push_back( base );
			DgnV7::Element arrow;
			arrow.sym = ks;
			arrow.pts = { P2[2], P2[3], P2[5] };
			out.push_back( arrow );
			DgnV7::Element stem;
			stem.sym = ks;
			stem.pts = { P2[6], P2[7], P2[9] };
			out.push_back( stem );
			// výška textu v metrech výkresu: z mapování dvou bodů svislice
			const double stemLen = std::hypot( P2[7].x - P2[6].x, P2[7].y - P2[6].y );
			const double stemLocal = ( g.segs[7] - g.segs[6] ).norm();
			const double th = stemLocal > 0 ? g.textH * stemLen / stemLocal : 0.0;
			for ( int k = 0; k < g.texts.size(); ++k )
			{
				DgnV7::Element t;
				t.isText = true;
				t.sym = ks;
				t.textHeight = th;
				DgnV7::Point2 TP;
				if ( !map( view, g.textPos[static_cast<size_t>( k )], TP ) )
				{
					continue;
				}
				t.pts.push_back( TP );
				const QByteArray bytes = codec ? codec->fromUnicode( g.texts[k] ) : g.texts[k].toLatin1();
				t.text = std::string( bytes.constData(), static_cast<size_t>( bytes.size() ) );
				out.push_back( t );
			}
			continue;
		}
		if ( view >= 0 && isText( poly ) && poly->size() > 0 )
		{
			DgnV7::Element t;
			t.isText = true;
			t.sym.level = poly->hasMetaData( "qRezy.textLevel" ) ? poly->getMetaData( "qRezy.textLevel" ).toInt() : textLevel;
			if ( textColors.contains( t.sym.level ) )
			{
				t.sym.color = textColors.value( t.sym.level );
			}
			else
			{
				// barva hladiny podle seznamu hladin (např. POP_DVERE, POP_MISTN)
				t.sym.color = 0;
				for ( const Drawing::Layer& L : table.list )
				{
					if ( L.sym[0].level == t.sym.level )
					{
						t.sym.color = L.sym[0].color;
						break;
					}
				}
			}
			t.textHeight = poly->hasMetaData( "qRezy.textH" ) ? poly->getMetaData( "qRezy.textH" ).toDouble() : textHeight;
			DgnV7::Point2 P;
			if ( map( view, CCVector3d::fromArray( poly->getPoint( 0 )->u ), P ) )
			{
				t.pts.push_back( P );
				const QString str = poly->getMetaData( "qRezy.text" ).toString();
				const QByteArray bytes = codec ? codec->fromUnicode( str ) : str.toLatin1();
				t.text = std::string( bytes.constData(), static_cast<size_t>( bytes.size() ) );
				if ( poly->hasMetaData( "qRezy.textAng" ) )
				{
					t.textAngleDeg = poly->getMetaData( "qRezy.textAng" ).toDouble() * 57.29577951308232;
				}
				out.push_back( t );
			}
			continue;
		}
		if ( view < 0 || !poly->hasMetaData( Drawing::MetaCategory ) )
		{
			continue; // definice řezu apod.
		}
		const int cat = poly->getMetaData( Drawing::MetaCategory ).toInt();
		const bool hid = poly->getMetaData( Drawing::MetaHidden ).toBool();

		DgnV7::Element e;
		e.sym = table.get( cat, hid );
		if ( poly->getMetaData( "qRezy.solid" ).toBool() )
		{
			e.sym.style = 0; // plná čára (odkazová čára trámu)
		}
		if ( poly->hasMetaData( "qRezy.symLevel" ) )
		{
			// vlastní symbologie (severka – hladina 14 jako ve vzoru)
			e.sym.level = poly->getMetaData( "qRezy.symLevel" ).toInt();
			e.sym.color = poly->getMetaData( "qRezy.symColor" ).toInt();
			e.sym.style = 0;
			e.sym.weight = 0;
		}
		bool ok = true;
		for ( unsigned k = 0; k < poly->size() && ok; ++k )
		{
			DgnV7::Point2 P;
			ok = map( view, CCVector3d::fromArray( poly->getPoint( k )->u ), P );
			e.pts.push_back( P );
		}
		if ( ok && isArc( poly ) && e.pts.size() >= 3 )
		{
			// skutečný oblouk (typ 16) ze začátku, středu a konce
			const DgnV7::Point2& S = e.pts.front();
			const DgnV7::Point2& M = e.pts[e.pts.size() / 2];
			const DgnV7::Point2& E = e.pts.back();
			CCVector2d C;
			double r = 0.0;
			double a0 = 0.0;
			double sweep = 0.0;
			if ( arcFrom3( CCVector2d( S.x, S.y ), CCVector2d( M.x, M.y ), CCVector2d( E.x, E.y ), C, r, a0, sweep ) )
			{
				if ( sweep < 0 )
				{
					a0 += sweep;
					sweep = -sweep;
				}
				e.isArc = true;
				e.center = { C.x, C.y };
				e.radius = r;
				e.startDeg = a0 * RadToDeg;
				e.sweepDeg = sweep * RadToDeg;
			}
		}
		if ( ok )
		{
			out.push_back( e );
		}
	}
	return out;
}

int DrawTool::countCategory( int id ) const
{
	int n = 0;
	ccHObject* group = const_cast<DrawTool*>( this )->drawingGroup( false );
	if ( !group )
	{
		return 0;
	}
	for ( unsigned i = 0; i < group->getChildrenNumber(); ++i )
	{
		ccHObject* ch = group->getChild( i );
		if ( ch->isA( CC_TYPES::POLY_LINE ) && ch->hasMetaData( Drawing::MetaCategory ) && ch->getMetaData( Drawing::MetaCategory ).toInt() == id )
		{
			++n;
		}
	}
	return n;
}

int DrawTool::moveCategory( int fromId, int toId )
{
	int n = 0;
	ccHObject* group = drawingGroup( false );
	if ( !group )
	{
		return 0;
	}
	for ( unsigned i = 0; i < group->getChildrenNumber(); ++i )
	{
		ccHObject* ch = group->getChild( i );
		if ( ch->isA( CC_TYPES::POLY_LINE ) && ch->hasMetaData( Drawing::MetaCategory ) && ch->getMetaData( Drawing::MetaCategory ).toInt() == fromId )
		{
			auto* p = static_cast<ccPolyline*>( ch );
			applyLook( p, toId, ch->getMetaData( Drawing::MetaHidden ).toBool() );
			++n;
		}
	}
	// zpět by vracelo neexistující hladinu
	m_undo.clear();
	return n;
}

void DrawTool::refreshLooks()
{
	ccHObject* group = drawingGroup( false );
	if ( group )
	{
		for ( unsigned i = 0; i < group->getChildrenNumber(); ++i )
		{
			ccHObject* ch = group->getChild( i );
			if ( ch->isA( CC_TYPES::POLY_LINE ) && ch->hasMetaData( Drawing::MetaCategory ) )
			{
				auto* p = static_cast<ccPolyline*>( ch );
				applyLook( p, ch->getMetaData( Drawing::MetaCategory ).toInt(), ch->getMetaData( Drawing::MetaHidden ).toBool() );
			}
		}
	}
	if ( !Drawing::layerById( m_category ) )
	{
		m_category = Drawing::layerIdAt( 0 );
		Q_EMIT categoryChanged( m_category );
	}
	updateLineVisibility();
	redraw3D();
	updateStatus();
}

int DrawTool::importPrims( const std::vector<ImportPrim>& prims )
{
	UndoItem u;
	int n = 0;
	auto mark = [&n]( ccPolyline* p )
	{
		if ( p )
		{
			p->setMetaData( "qRezy.imported", true );
			++n;
		}
	};
	for ( const ImportPrim& ip : prims )
	{
		if ( ip.kind == 0 )
		{
			for ( size_t k = 0; k + 1 < ip.pts.size(); ++k )
			{
				mark( addLine( ip.pts[k], ip.pts[k + 1], ip.cat, ip.hidden, &u ) );
			}
		}
		else if ( ip.kind == 1 )
		{
			if ( ip.radius <= 0.0 )
			{
				continue;
			}
			if ( std::abs( ip.sweep ) >= TwoPi - 1e-6 )
			{
				// kružnice = dva půloblouky
				mark( addPolyline( arcPoints( ip.center, ip.radius, ip.a0, TwoPi / 2 ), ip.cat, ip.hidden, true, &u ) );
				mark( addPolyline( arcPoints( ip.center, ip.radius, ip.a0 + TwoPi / 2, TwoPi / 2 ), ip.cat, ip.hidden, true, &u ) );
			}
			else
			{
				mark( addPolyline( arcPoints( ip.center, ip.radius, ip.a0, ip.sweep ), ip.cat, ip.hidden, true, &u ) );
			}
		}
		else if ( ip.kind == 2 && !ip.pts.empty() && !ip.text.isEmpty() )
		{
			ccPolyline* t = addText( ip.pts.front(), ip.text, &u );
			if ( t )
			{
				t->setMetaData( "qRezy.textLevel", ip.textLevel );
				t->setMetaData( "qRezy.textH", ip.textHeight );
			}
			mark( t );
		}
	}
	pushUndo( std::move( u ) );
	updateLineVisibility();
	redraw3D();
	return n;
}

int DrawTool::countImported() const
{
	int n = 0;
	ccHObject* group = const_cast<DrawTool*>( this )->drawingGroup( false );
	if ( group )
	{
		for ( unsigned i = 0; i < group->getChildrenNumber(); ++i )
		{
			if ( group->getChild( i )->hasMetaData( "qRezy.imported" ) )
			{
				++n;
			}
		}
	}
	return n;
}

void DrawTool::buildDoor( const CCVector2d& A, const CCVector2d& B, const CCVector2d& side, bool window )
{
	const double L = dist( A, B );
	if ( L < 1e-9 )
	{
		return;
	}
	const CCVector2d u = ( B - A ) / L;
	CCVector2d n( -u.y, u.x );
	if ( ( side - A ).dot( n ) < 0 )
	{
		n = n * -1.0;
	}
	const int door = 6;   // hladina DVERE
	const int popDoor = 8; // hladina POP_DVERE
	UndoItem undo;
	// dveře: křídlo kolmo na otvor z bodu závěsu, oblouk se středem v závěsu do druhého konce otvoru (okno jen kóta)
	if ( !window )
	{
		addLine( A, A + n * L, door, false, &undo );
		const double a0 = std::atan2( n.y, n.x );
		const double sw = std::atan2( n.x * u.y - n.y * u.x, n.dot( u ) );
		addPolyline( arcPoints( A, L, a0, sw ), door, false, true, &undo );
	}
	// kóta: středem otvoru kolmo na stranu křídla (délka křídla), na druhou stranu čárka 10 cm
	const CCVector2d M = ( A + B ) * 0.5;
	addLine( M, M + n * L, popDoor, false, &undo );
	addLine( M, M - n * ( 0.10 * m_scale ), popDoor, false, &undo );
	// texty podél kóty, čitelně NA OBRAZOVCE (půdorys může být natočený): zleva doprava / zdola nahoru;
	// „nad“ čarou šířka, pod ní výška
	const CCVector2d t = readableDir( n ); // svislá kóta se čte zdola nahoru (zprava)
	const CCVector2d up( -t.y, t.x );
	const CCVector2d C = M + n * ( L / 2.0 );
	const double th = QSettings().value( QStringLiteral( "qRezy/userTextHeight" ), 0.125 ).toDouble() * m_scale;
	const double gap = 0.05 * m_scale;
	const QString wTxt = QString::number( static_cast<int>( std::lround( L / m_scale * 100.0 ) ) * 10 );
	const double ang = std::atan2( t.y, t.x );
	if ( ccPolyline* tx = addText( C - t * ( 0.75 * th * wTxt.size() / 2.0 ) + up * gap, wTxt, &undo ) )
	{
		tx->setMetaData( "qRezy.textAng", ang );
		tx->setMetaData( "qRezy.textLevel", popDoor );
	}
	pushUndo( std::move( undo ) );
	m_doorPend = true;
	m_doorHeightTx = nullptr;
	m_doorKind = window ? 1 : 0;
	m_doorC = m_frame.to3D( C, false );
	m_doorA3 = m_frame.to3D( A, false );
	m_doorB3 = m_frame.to3D( B, false );
	m_doorT = m_frame.to3D( C + t, false ) - m_doorC;
	m_doorUp = m_frame.to3D( C + up, false ) - m_doorC;
	redraw2D();
	updateStatus();
	// výška otvoru: pomocný řez kolmo přes střed otvoru (pohled podél zdi); u okna si místo řezu určí uživatel
	// (2 kliky, Enter = automaticky kolmo přes střed)
	if ( m_frame.plan )
	{
		const CCVector2d A = M - n * ( 1.0 * m_scale );
		const CCVector2d B = M + n * ( 1.0 * m_scale );
		const CCVector2d S = M + u * ( 1.0 * m_scale );
		if ( window )
		{
			startSecPick( 1, A, B, S );
		}
		else
		{
			m_secAutoA = A; // pro opakovaný pomocný řez (C)
			m_secAutoB = B;
			m_secAutoS = S;
			emitAuxSection( A, B, S );
			Q_EMIT doorHeightWanted( m_doorKind );
		}
	}
}

void DrawTool::emitAuxSection( const CCVector2d& A, const CCVector2d& B, const CCVector2d& S )
{
	const CCVector3d P0 = m_frame.to3D( A, false );
	const CCVector3d P1 = m_frame.to3D( B, false );
	const CCVector3d S3 = m_frame.to3D( S, false );
	Q_EMIT sectionDefined( 2, P0.x, P0.y, P1.x, P1.y, S3.x, S3.y );
}

void DrawTool::startSecPick( int kind, const CCVector2d& autoA, const CCVector2d& autoB, const CCVector2d& autoS )
{
	m_secAutoA = autoA;
	m_secAutoB = autoB;
	m_secAutoS = autoS;
	// až po dokončení kliku (volající ještě nastavuje stav nástroje): přepnout do nástroje Pomocný řez –
	// stejné trasování, Ortho, přichytávání a šipky; po zadání se vrátí do popisu místnosti / okna
	QTimer::singleShot( 0, this, [this, kind]()
	{
		if ( m_mode != Mode::RoomLabel && m_mode != Mode::Opening && m_mode != Mode::Door )
		{
			return;
		}
		m_defKind = 2;
		setMode( Mode::SectionDef );
		m_secReturn = kind;
		m_flash = kind == 1 ? QStringLiteral( "Okno: zadejte pomocný řez – 2 body a strana pohledu (Enter = kolmo přes střed okna, Esc = bez řezu)" )
		          : kind == 3 ? QStringLiteral( "Dveře: zadejte pomocný řez – 2 body a strana pohledu (Enter = kolmo přes střed dveří, Esc = bez řezu)" )
		                      : QStringLiteral( "Popis místnosti: zadejte pomocný řez – 2 body a strana pohledu (Enter = přes těžiště, Esc = bez řezu)" );
		updateStatus();
		updateTip();
		redraw2D();
	} );
}

void DrawTool::finishSecReturn( bool done )
{
	const int kind = m_secReturn;
	m_secReturn = 0;
	if ( done )
	{
		Q_EMIT doorHeightWanted( kind == 3 ? 0 : kind ); // 3 = dveře (opakovaný řez klávesou C)
		if ( kind == 2 )
		{
			m_flash = QStringLiteral( "Popis místnosti: výměra %1 m² – v pomocném řezu klikněte podlahu a strop, Enter" ).arg( m_roomArea, 0, 'f', 2 );
		}
	}
	m_mode = m_prevMode; // zpět do popisu místnosti / okna (obrys místnosti zůstává); prvek čeká na výšku dál (C = nový řez, pravé = ukončit)
	Q_EMIT modeChanged( m_mode );
	resetTool();
	updateStatus();
	keepCrossCursor();
	updateTip();
	redraw2D();
}

bool DrawTool::writeDoorHeight( const QString& text, double zFloor, double zSill, double zHead )
{
	if ( !m_doorPend )
	{
		return false;
	}
	// prvek čeká dál (do pravého) – nové zapsání přepíše předchozí text výšky téhož otvoru
	const CCVector2d C = m_frame.toUV( m_doorC );
	CCVector2d t = m_frame.toUV( m_doorC + m_doorT ) - C;
	CCVector2d up = m_frame.toUV( m_doorC + m_doorUp ) - C;
	if ( t.norm() < 1e-12 || up.norm() < 1e-12 )
	{
		return false;
	}
	t.normalize();
	up.normalize();
	const double th = QSettings().value( QStringLiteral( "qRezy/userTextHeight" ), 0.125 ).toDouble() * m_scale;
	const double gap = 0.05 * m_scale;
	UndoItem undo;
	if ( m_doorHeightTx && lineExists( m_doorHeightTx ) )
	{
		removeLine( m_doorHeightTx, &undo );
	}
	m_doorHeightTx = nullptr;
	if ( ccPolyline* tx = addText( C - t * ( 0.75 * th * text.size() / 2.0 ) - up * ( gap + th ), text, &undo ) )
	{
		m_doorHeightTx = tx;
		tx->setMetaData( "qRezy.textAng", std::atan2( t.y, t.x ) );
		tx->setMetaData( "qRezy.textLevel", 8 );
		// výšky otvoru (Bpv) a jeho konce → parapet a nadpraží v řezu (RezDock::applyRoomLevels)
		if ( std::isfinite( zHead ) )
		{
			tx->setMetaData( "qRezy.openKind", m_doorKind ); // 0 dveře, 1 okno
			tx->setMetaData( "qRezy.openA", QStringLiteral( "%1 %2" ).arg( m_doorA3.x, 0, 'f', 4 ).arg( m_doorA3.y, 0, 'f', 4 ) );
			tx->setMetaData( "qRezy.openB", QStringLiteral( "%1 %2" ).arg( m_doorB3.x, 0, 'f', 4 ).arg( m_doorB3.y, 0, 'f', 4 ) );
			tx->setMetaData( "qRezy.openZHead", zHead );
			if ( std::isfinite( zFloor ) )
				tx->setMetaData( "qRezy.openZFloor", zFloor );
			if ( m_doorKind == 1 && std::isfinite( zSill ) )
				tx->setMetaData( "qRezy.openZSill", zSill );
		}
	}
	pushUndo( std::move( undo ) );
	redraw2D();
	return true;
}

// ---------------------------------------------------------------- popis místnosti

DrawTool::RoomGeom DrawTool::roomGeom( const CCVector2d& cursor ) const
{
	// rozměry podle vzoru uživatele (pudorys_v7, 16. 11.), h = výška vložených textů (0,125 m):
	// rámeček ≈ 3,5h × 3,56h ze dvou buněk nad sebou (podlaha / světlá výška), číslo 2h nad rámečkem,
	// výměra s m² pod rámečkem, název vystředěný pod ní
	RoomGeom g;
	const double va = m_frame.plan ? viewAngle() : 0.0;
	g.R = CCVector2d( std::cos( va ), std::sin( va ) );
	g.U = CCVector2d( -std::sin( va ), std::cos( va ) );
	const double h = QSettings().value( QStringLiteral( "qRezy/userTextHeight" ), 0.125 ).toDouble() * m_scale;
	g.h = h;
	const double cellH = 1.78 * h;
	const double wText = std::max( romansAdvance( m_roomLab.floor, h ), romansAdvance( m_roomLab.height, h ) );
	const double W = std::max( 3.0 * h, wText + 0.4 * h );
	const CCVector2d& R = g.R;
	const CCVector2d& U = g.U;
	// kurzor: s odkazovou čárou = levá hrana u dělicí čáry, jinak střed rámečku
	const CCVector2d O = m_roomLab.leader ? cursor + U * cellH : cursor - R * ( W / 2.0 ) + U * cellH; // levý horní roh rámečku
	const CCVector2d A = O;
	const CCVector2d B = O + R * W;
	const CCVector2d Cc = O + R * W - U * ( 2.0 * cellH );
	const CCVector2d D = O - U * ( 2.0 * cellH );
	g.lines = { { A, B }, { B, Cc }, { Cc, D }, { D, A }, { O - U * cellH, O + R * W - U * cellH } };
	g.leftMid = O - U * cellH;
	auto centered = [&]( const QString& s, double factor, double baseY, int level )
	{
		const double w = romansAdvance( s, h * factor );
		g.texts.push_back( { O + R * ( W / 2.0 - w / 2.0 ) + U * baseY, s, factor, level } );
	};
	centered( m_roomLab.number, 2.0, 0.37 * h, 13 );                    // číslo nad rámečkem
	centered( m_roomLab.floor, 1.0, -0.5 * cellH - 0.5 * h, 12 );       // podlaha (horní buňka)
	centered( m_roomLab.height, 1.0, -1.5 * cellH - 0.5 * h, 12 );      // světlá výška (dolní buňka)
	// výměra „xx.xx m²“ vystředěná pod rámečkem
	const double yArea = -2.0 * cellH - 1.74 * h;
	const QString areaTxt = m_roomLab.area + QStringLiteral( " m" );
	const double supF = 0.56;
	const double wArea = romansAdvance( areaTxt, h ) + 0.05 * h + romansAdvance( QStringLiteral( "2" ), h * supF );
	const double xArea = W / 2.0 - wArea / 2.0;
	g.texts.push_back( { O + R * xArea + U * yArea, areaTxt, 1.0, 12 } );
	g.texts.push_back( { O + R * ( xArea + romansAdvance( areaTxt, h ) + 0.05 * h ) + U * ( yArea + 0.82 * h ), QStringLiteral( "2" ), supF, 12 } ); // m²
	if ( !m_roomLab.name.isEmpty() )
	{
		centered( m_roomLab.name, 1.0, yArea - 1.49 * h, 12 );
	}
	return g;
}

double DrawTool::roomPolyArea( const std::vector<CCVector2d>& p ) const
{
	double a = 0.0;
	for ( size_t i = 0; i < p.size(); ++i )
	{
		const CCVector2d& u = p[i];
		const CCVector2d& v = p[( i + 1 ) % p.size()];
		a += u.x * v.y - v.x * u.y;
	}
	return std::abs( a ) / 2.0 / ( m_scale * m_scale );
}

void DrawTool::finishRoomPoly()
{
	if ( m_roomPoly.size() < 3 )
	{
		return;
	}
	m_roomArea = roomPolyArea( m_roomPoly );
	m_roomPolyDone = true;
	m_step = 0;
	// pomocný řez vodorovně na obrazovce přes těžiště obrysu
	CCVector2d C( 0, 0 );
	double A = 0.0;
	for ( size_t i = 0; i < m_roomPoly.size(); ++i )
	{
		const CCVector2d& u = m_roomPoly[i];
		const CCVector2d& v = m_roomPoly[( i + 1 ) % m_roomPoly.size()];
		const double c = u.x * v.y - v.x * u.y;
		A += c;
		C += ( u + v ) * c;
	}
	if ( std::abs( A ) > 1e-12 )
	{
		C = C / ( 3.0 * A );
	}
	else
	{
		C = m_roomPoly.front();
	}
	m_doorPend = true;
	m_doorKind = 2;
	// místo pomocného řezu si určí uživatel (2 kliky); Enter = automaticky vodorovně přes těžiště
	const double va = viewAngle();
	const CCVector2d R( std::cos( va ), std::sin( va ) );
	const CCVector2d U( -std::sin( va ), std::cos( va ) );
	startSecPick( 2, C - R * ( 1.0 * m_scale ), C + R * ( 1.0 * m_scale ), C + U * ( 1.0 * m_scale ) );
	m_flash = QStringLiteral( "Popis místnosti: výměra %1 m² – klikněte 2 body pomocného řezu a stranu pohledu (Enter = přes těžiště)" ).arg( m_roomArea, 0, 'f', 2 );
}

std::vector<CCVector2d> DrawTool::circlePts( const CCVector2d& c, double r ) const
{
	std::vector<CCVector2d> p;
	for ( int k = 0; k <= 24; ++k )
	{
		const double a = 2.0 * 3.14159265358979323846 * k / 24.0;
		p.push_back( c + CCVector2d( std::cos( a ), std::sin( a ) ) * r );
	}
	return p;
}

void DrawTool::startRoomPlace( const RoomLabelData& d )
{
	m_roomLab = d;
	m_roomPlacing = true;
	m_doorPend = false;
	m_roomPolyLab = m_roomPolyDone ? m_roomPoly : std::vector<CCVector2d>(); // obrys pro podlahu / strop v řezech
	m_roomPoly.clear();
	m_roomPolyDone = false;
	if ( m_mode != Mode::RoomLabel )
	{
		m_mode = Mode::RoomLabel;
		Q_EMIT modeChanged( m_mode );
	}
	m_step = 0;
	updateStatus();
	updateTip();
	redraw2D();
}

void DrawTool::ensureParkWin()
{
	// odstavné okno (rychlé kreslení čar) – samostatné okno bez rodiče; nesmí se nikdy ukázat
	// (na Windows se ukázalo jako černá čára přes celou obrazovku)
	if ( m_parkWin || !m_app )
	{
		return;
	}
	m_app->createGLWindow( m_parkWin, m_parkWidget );
	if ( m_parkWidget )
	{
		m_parkWidget->setAttribute( Qt::WA_DontShowOnScreen, true );
		m_parkWidget->setWindowFlags( Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput );
		m_parkWidget->setGeometry( -32000, -32000, 1, 1 );
		m_parkWidget->hide();
	}
}

int DrawTool::nextRoomLabelId()
{
	int id = 1;
	if ( ccHObject* g = drawingGroup( false ) )
	{
		for ( unsigned i = 0; i < g->getChildrenNumber(); ++i )
		{
			id = std::max( id, g->getChild( i )->getMetaData( "qRezy.roomLabelId" ).toInt() + 1 );
		}
	}
	return id;
}

std::vector<ccPolyline*> DrawTool::roomLabelParts( int id )
{
	std::vector<ccPolyline*> out;
	ccHObject* g = drawingGroup( false );
	if ( !g || id <= 0 )
	{
		return out;
	}
	for ( unsigned i = 0; i < g->getChildrenNumber(); ++i )
	{
		ccHObject* ch = g->getChild( i );
		if ( ch->isA( CC_TYPES::POLY_LINE ) && ch->getMetaData( "qRezy.roomLabelId" ).toInt() == id )
		{
			out.push_back( static_cast<ccPolyline*>( ch ) );
		}
	}
	return out;
}

bool DrawTool::rebuildRoomLabel( int id, const RoomLabelData& d )
{
	const std::vector<ccPolyline*> parts = roomLabelParts( id );
	ccPolyline* frame = nullptr;
	for ( ccPolyline* p : parts )
	{
		if ( p->hasMetaData( "qRezy.roomCursor" ) )
		{
			frame = p;
		}
	}
	if ( !frame )
	{
		return false;
	}
	auto uv = []( const QVariant& v )
	{
		const QStringList p = v.toString().split( ' ', Qt::SkipEmptyParts );
		return p.size() == 2 ? CCVector2d( p[0].toDouble(), p[1].toDouble() ) : CCVector2d( 0, 0 );
	};
	const CCVector2d cursor = uv( frame->getMetaData( "qRezy.roomCursor" ) );
	// obrys místnosti (pro podlahu / strop v řezech) zůstává
	m_roomPolyLab.clear();
	for ( const QString& t : frame->getMetaData( "qRezy.roomPoly" ).toString().split( ';', Qt::SkipEmptyParts ) )
	{
		const QStringList xy = t.split( ' ', Qt::SkipEmptyParts );
		if ( xy.size() == 2 )
		{
			m_roomPolyLab.push_back( m_frame.toUV( CCVector3d( xy[0].toDouble(), xy[1].toDouble(), m_frame.O.z ) ) );
		}
	}
	const bool hadLeader = frame->hasMetaData( "qRezy.roomLead0" );
	m_roomLab = d;
	m_roomLab.leader = hadLeader; // odkazová čára zůstává, jak byla
	if ( hadLeader )
	{
		m_lead0 = uv( frame->getMetaData( "qRezy.roomLead0" ) );
		m_lead1 = uv( frame->getMetaData( "qRezy.roomLead1" ) );
	}
	UndoItem undo;
	for ( ccPolyline* p : parts )
	{
		removeLine( p, &undo );
	}
	buildRoomLabel( cursor, &undo, id );
	pushUndo( std::move( undo ) );
	m_flash = QStringLiteral( "Popis místnosti %1 upraven" ).arg( d.number );
	updateStatus();
	refreshLayer();
	redraw2D();
	return true;
}

void DrawTool::buildRoomLabel( const CCVector2d& cursor, UndoItem* extUndo, int reuseId )
{
	const RoomGeom g = roomGeom( cursor );
	const int labelId = reuseId > 0 ? reuseId : nextRoomLabelId();
	std::vector<ccPolyline*> made;
	const int popRoom = 9;  // hladina POP_MISTN
	const int popNum = 10;  // hladina POP_CISLA_MISTN
	const double hM = QSettings().value( QStringLiteral( "qRezy/userTextHeight" ), 0.125 ).toDouble(); // výška písma v DGN [m]
	const double ang = std::atan2( g.R.y, g.R.x );
	UndoItem ownUndo;
	UndoItem& undo = extUndo ? *extUndo : ownUndo;
	// rámeček: obvod jako uzavřená lomená čára, dělicí čára zvlášť
	ccPolyline* frame = addPolyline( { g.lines[0].first, g.lines[0].second, g.lines[1].second, g.lines[2].second, g.lines[0].first }, popRoom, false, false, &undo );
	made.push_back( frame );
	if ( frame )
	{
		// údaje popisu (úprava hotového popisu: Upravit text → okno popisu → postavit znovu na stejném místě)
		frame->setMetaData( "qRezy.roomCursor", QStringLiteral( "%1 %2" ).arg( cursor.x, 0, 'f', 5 ).arg( cursor.y, 0, 'f', 5 ) );
		frame->setMetaData( "qRezy.roomLabNo", m_roomLab.number );
		frame->setMetaData( "qRezy.roomLabFloor", m_roomLab.floor );
		frame->setMetaData( "qRezy.roomLabHeight", m_roomLab.height );
		frame->setMetaData( "qRezy.roomLabArea", m_roomLab.area );
		frame->setMetaData( "qRezy.roomLabName", m_roomLab.name );
		frame->setMetaData( "qRezy.roomLabFloorLocal", m_roomLab.floorLocal );
		if ( m_roomLab.leader )
		{
			frame->setMetaData( "qRezy.roomLead0", QStringLiteral( "%1 %2" ).arg( m_lead0.x, 0, 'f', 5 ).arg( m_lead0.y, 0, 'f', 5 ) );
			frame->setMetaData( "qRezy.roomLead1", QStringLiteral( "%1 %2" ).arg( m_lead1.x, 0, 'f', 5 ).arg( m_lead1.y, 0, 'f', 5 ) );
		}
	}
	if ( frame && m_roomPolyLab.size() >= 3 )
	{
		// údaje pro podlahu a strop místnosti v řezech: obrys (lokálně x, y), podlaha Bpv, světlá výška
		auto num = []( QString t, bool& ok )
		{
			t = t.trimmed().replace( ',', '.' );
			t.remove( QRegularExpression( QStringLiteral( "[^0-9.+\\-]" ) ) );
			return t.toDouble( &ok );
		};
		bool okF = false;
		bool okH = false;
		double fl = num( m_roomLab.floor, okF );
		if ( std::isfinite( m_roomLab.floorBpv ) )
		{
			fl = m_roomLab.floorBpv; // i při místní výšce v popisu (±0,000) se ukládá Bpv
			okF = true;
		}
		const double hh = num( m_roomLab.height, okH );
		QStringList pl;
		for ( const CCVector2d& q : m_roomPolyLab )
		{
			const CCVector3d Q = m_frame.to3D( q, false );
			pl << QStringLiteral( "%1 %2" ).arg( Q.x, 0, 'f', 4 ).arg( Q.y, 0, 'f', 4 );
		}
		frame->setMetaData( "qRezy.roomPoly", pl.join( ';' ) );
		frame->setMetaData( "qRezy.roomNo", m_roomLab.number );
		if ( okF )
			frame->setMetaData( "qRezy.roomFloor", fl );
		if ( okH && hh > 0.0 )
			frame->setMetaData( "qRezy.roomHeight", hh );
	}
	made.push_back( addLine( g.lines[4].first, g.lines[4].second, popRoom, false, &undo ) );
	for ( const RoomGeom::Txt& t : g.texts )
	{
		if ( t.s.isEmpty() )
		{
			continue;
		}
		if ( ccPolyline* tx = addText( t.P, t.s, &undo ) )
		{
			made.push_back( tx );
			tx->setMetaData( "qRezy.textAng", ang );
			tx->setMetaData( "qRezy.textLevel", t.level );
			tx->setMetaData( "qRezy.textH", hM * t.factor );
			tx->setMetaData( "qRezy.textHL", g.h * t.factor );
		}
	}
	if ( m_roomLab.leader )
	{
		const double rc = 0.2 * g.h; // kroužek Ø 5 cm při písmu 0,125 m
		made.push_back( addPolyline( circlePts( m_lead0, rc ), popNum, false, false, &undo ) );
		CCVector2d d = m_lead1 - m_lead0;
		const CCVector2d s0 = d.norm() > rc ? m_lead0 + d * ( rc / d.norm() ) : m_lead0;
		made.push_back( addPolyline( { s0, m_lead1, g.leftMid }, popRoom, false, false, &undo ) );
	}
	// všechny části popisu drží pohromadě (výběr jedné = celý popis)
	for ( ccPolyline* p : made )
	{
		if ( p )
		{
			p->setMetaData( "qRezy.roomLabelId", labelId );
		}
	}
	if ( extUndo )
	{
		return;
	}
	pushUndo( std::move( ownUndo ) );
	m_flash = QStringLiteral( "Popis místnosti %1 umístěn" ).arg( m_roomLab.number );
	m_roomPlacing = false;
	m_step = 0;
	redraw2D();
	updateStatus();
	updateTip();
}


void DrawTool::togglePerfMeasure()
{
	if ( !PerfStats::on() )
	{
		PerfStats::data().clear();
		PerfStats::on() = true;
		if ( !m_perfWall )
		{
			m_perfWall = new QElapsedTimer;
		}
		m_perfWall->start();
		if ( !m_perfStop )
		{
			m_perfStop = new QTimer( this );
			m_perfStop->setSingleShot( true );
			connect( m_perfStop, &QTimer::timeout, this, [this]() { if ( PerfStats::on() ) togglePerfMeasure(); } );
		}
		m_perfStop->start( 15000 );
		m_flash = QStringLiteral( "Měření plynulosti: hýbejte myší po výkresu tak, jak to seká (15 s, F12 = ukončit dřív)" );
		updateStatus();
		return;
	}
	PerfStats::on() = false;
	if ( m_perfStop )
	{
		m_perfStop->stop();
	}
	const double wall = m_perfWall ? m_perfWall->nsecsElapsed() / 1e9 : 0.0;
	QStringList lines;
	ccHObject* grp = drawingGroup( false );
	lines << QStringLiteral( "[Řezy] Měření plynulosti – %1 s, objektů ve výkresu %2, režim %3" )
	             .arg( wall, 0, 'f', 1 )
	             .arg( grp ? grp->getChildrenNumber() : 0u )
	             .arg( static_cast<int>( m_mode ) );
	auto perSec = [wall]( long long n ) { return wall > 0.01 ? n / wall : 0.0; };
	const auto& d = PerfStats::data();
	auto it = d.find( "mouseMove" );
	if ( it != d.end() )
	{
		lines << QStringLiteral( "  pohybů myši: %1 (%2 /s)" ).arg( it->second.n ).arg( perSec( it->second.n ), 0, 'f', 0 );
	}
	it = d.find( "paint (vykreslení okna)" );
	if ( it != d.end() )
	{
		lines << QStringLiteral( "  překreslení okna: %1 (%2 /s)" ).arg( it->second.n ).arg( perSec( it->second.n ), 0, 'f', 0 );
	}
	for ( const auto& kv : d )
	{
		lines << QStringLiteral( "  %1  n=%2  průměr %3 ms  max %4 ms" )
		             .arg( QString::fromUtf8( kv.first.c_str() ), -30 )
		             .arg( kv.second.n )
		             .arg( kv.second.n ? kv.second.sum / kv.second.n : 0.0, 0, 'f', 2 )
		             .arg( kv.second.max, 0, 'f', 2 );
	}
	const QString report = lines.join( QLatin1Char( '\n' ) );
	if ( m_app )
	{
		for ( const QString& l : lines )
		{
			m_app->dispToConsole( l, ccMainAppInterface::STD_CONSOLE_MESSAGE );
		}
	}
	if ( QClipboard* cb = QApplication::clipboard() )
	{
		cb->setText( report );
	}
	m_flash = QStringLiteral( "Měření plynulosti hotovo – výsledek je v konzoli a ve schránce (Ctrl+V)" );
	updateStatus();
	QMessageBox::information( nullptr, QStringLiteral( "Řezy – měření plynulosti" ), report + QStringLiteral( "\n\nVýsledek je zkopírovaný ve schránce." ) );
}

void DrawTool::setSnapMask( int mask )
{
	m_snapMask = mask & SnapAll;
	QSettings().setValue( QStringLiteral( "qRezy/snapMask" ), m_snapMask );
	updateTip();
	redrawOverlay();
	Q_EMIT snapMaskChanged( m_snapMask );
}

void DrawTool::setSnapOn( bool on )
{
	m_snapOn = on;
	QSettings().setValue( QStringLiteral( "qRezy/snapOn" ), on );
	m_flash = on ? QStringLiteral( "Přichytávání ZAPNUTO (F9)" ) : QStringLiteral( "Přichytávání VYPNUTO (F9) – trasování a Ortho platí dál" );
	updateStatus();
	updateTip();
	redrawOverlay();
	Q_EMIT snapOnChanged( on );
}

void DrawTool::testExtendTo()
{
	// samotest Prodloužit k čáře: cíl svislá x=5; čáry krátké (prodloužit), přesahující (zkrátit), lomená, rovnoběžná (přeskočit)
	const double s = m_scale;
	UndoItem u;
	ccPolyline* tgt = addLine( CCVector2d( 5, -10 ) * s, CCVector2d( 5, 10 ) * s, 0, false, &u );
	ccPolyline* l1 = addLine( CCVector2d( 0, 0 ) * s, CCVector2d( 3, 0 ) * s, 0, false, &u );
	ccPolyline* l2 = addLine( CCVector2d( 7, 1 ) * s, CCVector2d( 1, 1 ) * s, 0, false, &u );
	ccPolyline* l3 = addLine( CCVector2d( 0, 2 ) * s, CCVector2d( 4, 3 ) * s, 0, false, &u );
	ccPolyline* par = addLine( CCVector2d( 6, 0 ) * s, CCVector2d( 6, 5 ) * s, 0, false, &u );
	pushUndo( std::move( u ) );
	setMode( Mode::ExtendTo );
	setSelection( { l1, l2, l3, par } );
	int skipped = 0;
	const int n = extendAllTo( tgt, skipped );
	auto chk = [&]( ccPolyline* p, CCVector2d A, CCVector2d B )
	{
		CCVector2d a;
		CCVector2d b;
		lineEnds( p, a, b );
		return ( a - A * s ).norm() < 1e-6 && ( b - B * s ).norm() < 1e-6;
	};
	fprintf( stderr, "[testExtendTo] upraveno=%d preskoceno=%d (ocek. 3/1)\n", n, skipped );
	fprintf( stderr, "[testExtendTo] prodlouzit: %s\n", chk( l1, CCVector2d( 0, 0 ), CCVector2d( 5, 0 ) ) ? "OK" : "FAIL" );
	fprintf( stderr, "[testExtendTo] zkratit: %s\n", chk( l2, CCVector2d( 5, 1 ), CCVector2d( 1, 1 ) ) ? "OK" : "FAIL" );
	fprintf( stderr, "[testExtendTo] sikma: %s\n", chk( l3, CCVector2d( 0, 2 ), CCVector2d( 5, 3.25 ) ) ? "OK" : "FAIL" );
	fprintf( stderr, "[testExtendTo] rovnobezna beze zmeny: %s\n", chk( par, CCVector2d( 6, 0 ), CCVector2d( 6, 5 ) ) ? "OK" : "FAIL" );
}

void DrawTool::testRoom()
{
	// samotest popisu místnosti: postavit, přesunout celý (výběr jedné části), upravit podlahu
	setMode( Mode::RoomLabel );
	m_roomLab = RoomLabelData();
	m_roomLab.number = QStringLiteral( "103" );
	m_roomLab.floor = QStringLiteral( "1.000" );
	m_roomLab.height = QStringLiteral( "2.650" );
	m_roomLab.area = QStringLiteral( "6.31" );
	m_roomLab.name = QStringLiteral( "Stodola" );
	m_roomLab.floorBpv = 1.0;
	m_roomPolyLab = { CCVector2d( 1, 1 ) * m_scale, CCVector2d( 5, 1 ) * m_scale, CCVector2d( 5, 4 ) * m_scale, CCVector2d( 1, 4 ) * m_scale };
	buildRoomLabel( CCVector2d( 3, 2.5 ) * m_scale );
	ccHObject* g = drawingGroup( false );
	ccPolyline* frame = nullptr;
	for ( unsigned i = 0; g && i < g->getChildrenNumber(); ++i )
	{
		if ( g->getChild( i )->hasMetaData( "qRezy.roomCursor" ) )
			frame = static_cast<ccPolyline*>( g->getChild( i ) );
	}
	if ( !frame )
	{
		fprintf( stderr, "[testRoom] FAIL: rámeček nenalezen\n" );
		return;
	}
	const int id = frame->getMetaData( "qRezy.roomLabelId" ).toInt();
	setSelection( { frame } );
	fprintf( stderr, "[testRoom] id=%d casti=%zu vybrano=%zu vrcholu=%u\n", id, roomLabelParts( id ).size(), m_selSet.size(), frame->size() );
	const std::vector<CCVector2d> before = polyPoints( frame );
	UndoItem u;
	for ( ccPolyline* p : m_selSet )
		translateItem( p, CCVector2d( 2, 1 ) * m_scale, false, &u );
	pushUndo( std::move( u ) );
	const std::vector<CCVector2d> after = polyPoints( frame );
	bool same = before.size() == after.size();
	for ( size_t k = 0; same && k < before.size(); ++k )
		same = ( ( after[k] - before[k] ) - CCVector2d( 2, 1 ) * m_scale ).norm() < 1e-6;
	fprintf( stderr, "[testRoom] presun ramecku vsech vrcholu: %s\n", same ? "OK" : "FAIL" );
	RoomLabelData d = m_roomLab;
	d.floor = QStringLiteral( "1.200" );
	d.floorBpv = 1.2;
	const bool ok = rebuildRoomLabel( id, d );
	double fl = -1;
	for ( ccPolyline* p : roomLabelParts( id ) )
		if ( p->hasMetaData( "qRezy.roomFloor" ) )
			fl = p->getMetaData( "qRezy.roomFloor" ).toDouble();
	fprintf( stderr, "[testRoom] uprava=%d casti=%zu podlaha=%.3f\n", ok ? 1 : 0, roomLabelParts( id ).size(), fl );
	double z0 = 0, z1 = 0, z2 = 0;
	z0 = 100.0;
	heightsFromText( 1, QStringLiteral( "Vp=2080" ), z0, z1, z2, 0.0 );
	fprintf( stderr, "[testRoom] Vp=2080 -> %.3f ; okno: ", z1 );
	z0 = 100.0;
	heightsFromText( 0, QStringLiteral( "1500(900)" ), z0, z1, z2, 0.0 );
	fprintf( stderr, "parapet %.3f nadprazi %.3f\n", z1, z2 );
	fflush( stderr );
	redraw2D();
}

void DrawTool::testOffset()
{
	// samotest Rovnoběžky: zdrojová čára ZDI, v panelu OKNA + zakrytá → kopie musí být OKNA zakrytá (hladina z panelu)
	const int zdi = Drawing::layerIdForKey( 0 );
	const int okna = Drawing::layerIdForKey( 3 );
	setMode( Mode::Line );
	UndoItem u0;
	ccPolyline* src = addLine( CCVector2d( 2.0, 2.0 ) * m_scale, CCVector2d( 8.0, 2.0 ) * m_scale, zdi, false, &u0 );
	pushUndo( std::move( u0 ) );
	setCategory( okna );
	setHidden( true );
	auto report = [this]( const char* tag )
	{
		ccHObject* g = drawingGroup( false );
		ccHObject* last = g && g->getChildrenNumber() ? g->getChild( g->getChildrenNumber() - 1 ) : nullptr;
		if ( last )
		{
			auto* p = static_cast<ccPolyline*>( last );
			fprintf( stderr, "[testOffset] %s: posledni cat=%d hidden=%d barva=%d,%d,%d nazev=%s\n", tag, last->getMetaData( Drawing::MetaCategory ).toInt(),
			         last->getMetaData( Drawing::MetaHidden ).toBool() ? 1 : 0, p->getColor().r, p->getColor().g, p->getColor().b, qPrintable( last->getName() ) );
		}
	};
	fprintf( stderr, "[testOffset] zdi=%d okna=%d src cat=%d\n", zdi, okna, src ? src->getMetaData( Drawing::MetaCategory ).toInt() : -1 );
	setMode( Mode::Offset );
	select( src );
	m_step = 1;
	m_hasCursor = true;
	m_cursor = CCVector2d( 4.0, 3.0 ) * m_scale;
	onTypedValue( 0.5 );
	report( "typed" );
	if ( QWidget* w = m_win ? m_win->asWidget() : nullptr )
	{
		onDataPoint( QPoint( w->width() / 2, w->height() / 3 ) );
		report( "klik" );
	}
	fflush( stderr );
}

void DrawTool::testFill( int n )
{
	if ( !m_win )
	{
		return;
	}
	qputenv( "QREZY_BENCH", QByteArray::number( n ) );
	if ( QWidget* w = m_win->asWidget() )
	{
		m_mousePos = QPoint( w->width() / 2, w->height() / 2 );
	}
	benchFill();
	// několik čar vybrat (barva výběru)
	std::vector<ccPolyline*> sel;
	if ( ccHObject* g = drawingGroup( false ) )
	{
		for ( unsigned i = 0; i < g->getChildrenNumber() && sel.size() < 6; ++i )
		{
			if ( g->getChild( i )->isA( CC_TYPES::POLY_LINE ) && i % 7 == 3 )
			{
				sel.push_back( static_cast<ccPolyline*>( g->getChild( i ) ) );
			}
		}
	}
	setSelection( sel );
	redraw2D();
}
