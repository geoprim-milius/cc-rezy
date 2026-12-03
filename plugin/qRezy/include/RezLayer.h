#pragma once

// Vrstva popisků v okně: změřené body (značka + číslo + kód) a vložené texty.
// Kreslí se ve 2D průchodu (v popředí), poloha se promítá z 3D.

#include <ccHObject.h>

#include <QHash>
#include <QString>

#include <vector>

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

	~RezLayer() override;

protected:
	void drawMeOnly( CC_DRAW_CONTEXT& context ) override;

private:
	//! hotové textury textů (text + písmo + barva) – dřív se každý text při každém překreslení
	//! (i jen pohybu kříže) znovu vykreslil do obrázku a nahrál do grafické karty
	struct TexEntry
	{
		class QOpenGLTexture* tex = nullptr;
		int w = 0;
		int h = 0;
		int descent = 0;
		unsigned lastFrame = 0;
	};
	QHash<QString, TexEntry> m_texCache;
	//! velikost písma podle výšky textu v pixelech (klíč = px × 8) → pixelSize, stretch
	QHash<int, QPair<int, int>> m_fontCache;
	QString m_baseFontKey;
	class QOpenGLContext* m_ctx = nullptr;
	unsigned m_frame = 0;
	qint64 m_texPixels = 0; //!< součet pixelů textur v cache (limit paměti)
	void clearTexCache( bool canDelete );
};
