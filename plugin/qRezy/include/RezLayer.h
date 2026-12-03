#pragma once

// Vrstva popisků v okně: změřené body (značka + číslo + kód) a vložené texty.
// Kreslí se ve 2D průchodu (v popředí), poloha se promítá z 3D.

#include <ccGenericGLDisplay.h>
#include <ccHObject.h>

#include <QFont>
#include <QHash>
#include <QString>

#include <functional>
#include <vector>

class QOpenGLContext;
class QOpenGLFramebufferObject;
class QOpenGLFunctions_2_1;
class QOpenGLTexture;
class ccPolyline;

class RezLayer : public ccHObject
{
public:
	struct Item
	{
		CCVector3d P;        //!< poloha (lokální souřadnice mračna)
		CCVector3d up;       //!< směr „nahoru“ na obrazovce (pro výšku textu)
		QString text;
		double height = 0.0; //!< výška textu v lokálních jednotkách (0 = pevné písmo)
		bool marker = false; //!< značka bodu (křížek)
		ccColor::Rgb color = ccColor::Rgb( 255, 255, 255 );
		ccColor::Rgb markerColor = ccColor::Rgb( 255, 90, 255 );
		QString text2;       //!< druhý text za prvním (kód bodu)
		ccColor::Rgb color2 = ccColor::Rgb( 0, 230, 255 );
		bool background = false; //!< tmavý podklad pod textem
		std::vector<CCVector3d> segs; //!< úsečky po dvojicích (značka kóty), barva color
		float lineWidth = 1.5f;       //!< tloušťka úseček segs
		bool pin = false;
		CCVector3d dir = CCVector3d( 0, 0, 0 ); //!< směr textu (natočený text); nula = vodorovně na obrazovce
		QString text3;       //!< třetí text pod číslem (výška bodu)
		ccColor::Rgb color3 = ccColor::Rgb( 150, 255, 150 );    //!< špendlík (hrot v P, pevná velikost v pixelech)
	};

	RezLayer()
		: ccHObject( "Řezy – popisky" )
	{
		setVisible( true ); // prostý ccHObject je jinak „kontejner“ a nekreslí se
		setEnabled( true );
	}

	std::vector<Item> items;

	std::vector<Item> temp; //!< dočasné položky (náhled při přesunu, měření)

	//! čáry výkresu kreslené touto vrstvou místo CloudCompare (rychlé kreslení čar): skupina výkresu
	//! a „odstavné“ okno, ke kterému jsou čáry přiřazené (CloudCompare je proto ve 3D průchodu nekreslí)
	std::function<ccHObject*()> linesGroup;
	const ccGenericGLDisplay* linesDisplay = nullptr;

	~RezLayer() override;

protected:
	void drawMeOnly( CC_DRAW_CONTEXT& context ) override;

private:
	//! hotové textury textů (text + písmo + barva) – dřív se každý text při každém překreslení
	//! (i jen pohybu kříže) znovu vykreslil do obrázku a nahrál do grafické karty
	struct TexEntry
	{
		QOpenGLTexture* tex = nullptr;
		int w = 0;       //!< šířka obrázku (text začíná 1 px od levého kraje)
		int h = 0;       //!< výška obrázku = QFontMetrics::height
		int ascent = 0;
		int descent = 0;
		int bTop = 0;    //!< QFontMetrics::boundingRect(text).y()
		int bH = 0;      //!< … .height()
		int bW = 0;      //!< … .width()
		int advSp = 0;   //!< horizontalAdvance(text + 2 mezery) – posun kódu za číslem bodu
		unsigned lastFrame = 0;
	};
	QHash<QString, TexEntry> m_texCache;
	//! velikost písma podle výšky textu v pixelech (klíč = px × 8) → pixelSize, stretch
	QHash<int, QPair<int, int>> m_fontCache;
	QString m_baseFontKey;
	QOpenGLContext* m_ctx = nullptr;
	unsigned m_frame = 0;
	qint64 m_texPixels = 0; //!< součet pixelů textur v cache (limit paměti)
	//! celá vrstva (items) jako obrázek okna – při pouhém pohybu kříže se jen položí hotový
	QOpenGLFramebufferObject* m_fbo = nullptr;
	quint64 m_fboSig = 0;
	bool m_fboFailed = false;
	void clearTexCache( bool canDelete );
	TexEntry& texFor( const QString& text, const QFont& f, const ccColor::Rgb& col );
	void drawItem( QOpenGLFunctions_2_1* gl, const ccGLCameraParameters& cam, const QFont& base, const Item& it );
	//! text jako displayText CloudCompare (x, y v pixelech okna zdola, zarovnání vlevo dole), z cache
	void drawTextCC( QOpenGLFunctions_2_1* gl, double cx, double cy, const QString& text, const QFont& f, const ccColor::Rgb& col, int x, int y, float bkAlpha );
	quint64 signature( const ccGLCameraParameters& cam, const QFont& base, const std::vector<ccPolyline*>& lines ) const;
	std::vector<ccPolyline*> collectLines() const;
	//! čáry stejně jako ccPolyline::drawMeOnly ve 3D průchodu (barva, tloušťka, čárkování zakrytých)
	void drawLines( QOpenGLFunctions_2_1* gl, const ccGLCameraParameters& cam, const CC_DRAW_CONTEXT& context, const std::vector<ccPolyline*>& lines );

public:
	//! vypnout / zapnout ukládání vrstvy do obrázku okna (Shift+F12, pro případ potíží s grafikou)
	static bool& cacheEnabled();
};
