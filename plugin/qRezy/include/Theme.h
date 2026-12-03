#pragma once

// Vzhled pluginu (a celého CloudCompare): světlý (původní), AutoCAD tmavý, Geoprim.
// Uloženo v QSettings qRezy/theme ("" = světlý, "acad", "geoprim"),
// pozadí okna s mračnem qRezy/bgMode (0 tmavé, 1 světlé, 2 šedé – výchozí), odstín šedé qRezy/bgGray.

#include <QString>

class ccMainAppInterface;

namespace Theme
{
	QString current();
	//! nastaví vzhled celé aplikace (stylesheet, písmo); ikony je pak potřeba obnovit
	void apply( const QString& theme );
	//! pozadí okna s mračnem: BgDark (podle vzhledu) / BgLight / BgGray (odstín grayLevel)
	enum BgMode
	{
		BgDark = 0,
		BgLight = 1,
		BgGray = 2
	};
	void applyBackground( int mode, ccMainAppInterface* app );
	int backgroundMode(); //!< qRezy/bgMode, výchozí šedé
	bool darkBackground();
	int grayLevel(); //!< odstín šedého pozadí 0–255 (qRezy/bgGray, výchozí 190)
	void setGrayLevel( int v );
}
