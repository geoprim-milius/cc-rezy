#include "qRezy.h"
#include "RezDock.h"
#include "Theme.h"

#include <QApplication>
#include <QDockWidget>
#include <QMainWindow>
#include <QSettings>
#include <QTimer>
#include <QToolBar>

qRezy::qRezy( QObject* parent )
	: QObject( parent )
	, ccStdPluginInterface( ":/CC/plugin/qRezy/info.json" )
{
}

void qRezy::onNewSelection( const ccHObject::Container& selectedEntities )
{
	if ( m_dock )
	{
		m_dock->onSelectionChanged( selectedEntities );
	}
}

QList<QAction*> qRezy::getActions()
{
	if ( !m_action )
	{
		m_action = new QAction( QStringLiteral( "Řezy" ), this );
		m_action->setToolTip( QStringLiteral( "Řezy mračnem bodů – panel pro řez a kreslení" ) );
		m_action->setIcon( getIcon() );
		connect( m_action, &QAction::triggered, this, &qRezy::showDock );
		// pojistka po pracovním režimu: když si CloudCompare při posledním zavření uložil schované lišty a panely
		// (DB Tree, Properties…), po startu je vrátit – nemusí se pak dávat Reset all GUI elements
		QTimer::singleShot( 1500, this, [this]() { restoreLayoutIfEmpty(); } );
		if ( !qEnvironmentVariableIsEmpty( "QREZY_TEST_DIR" ) )
		{
			// samotest (porovnání obrazovek): po spuštění otevřít Řezy a projít zkoušku
			QTimer::singleShot( 3000, this, [this]()
			{
				showDock();
				if ( m_dock )
				{
					m_dock->selfTest();
				}
			} );
		}
	}
	return { m_action };
}

void qRezy::restoreLayoutIfEmpty()
{
	QMainWindow* mw = m_app ? m_app->getMainWindow() : nullptr;
	if ( !mw || !mw->isVisible() )
	{
		return;
	}
	if ( m_dock && QSettings().value( QStringLiteral( "qRezy/workMode" ), false ).toBool() && m_dock->isVisible() )
	{
		return; // Řezy už jsou otevřené v pracovním režimu – tam je to záměr
	}
	bool anyBar = false;
	for ( QToolBar* tb : mw->findChildren<QToolBar*>( QString(), Qt::FindDirectChildrenOnly ) )
	{
		if ( tb->objectName().startsWith( QStringLiteral( "qRezy" ) ) )
		{
			continue;
		}
		anyBar = anyBar || tb->isVisible();
	}
	bool anyDock = false;
	for ( QDockWidget* dw : mw->findChildren<QDockWidget*>( QString(), Qt::FindDirectChildrenOnly ) )
	{
		if ( dw == m_dock || dw->windowTitle().startsWith( QStringLiteral( "Řezy" ) ) )
		{
			continue;
		}
		anyDock = anyDock || dw->isVisible();
	}
	if ( anyBar || anyDock )
	{
		return;
	}
	const QByteArray saved = QSettings().value( QStringLiteral( "qRezy/workSavedState" ) ).toByteArray();
	if ( !saved.isEmpty() )
	{
		mw->restoreState( saved );
	}
	for ( QToolBar* tb : mw->findChildren<QToolBar*>( QString(), Qt::FindDirectChildrenOnly ) )
	{
		if ( !tb->objectName().startsWith( QStringLiteral( "qRezy" ) ) && !tb->isVisible() && saved.isEmpty() )
		{
			tb->show();
		}
	}
	for ( QDockWidget* dw : mw->findChildren<QDockWidget*>( QString(), Qt::FindDirectChildrenOnly ) )
	{
		if ( dw != m_dock && !dw->windowTitle().startsWith( QStringLiteral( "Řezy" ) ) && !dw->isVisible() && ( saved.isEmpty() || dw->objectName() == QStringLiteral( "DockableDBTree" ) ) )
		{
			dw->show();
		}
	}
	m_app->dispToConsole( QStringLiteral( "[Řezy] Lišty a panely CloudCompare byly schované (zavření v Pracovním režimu) – vráceny." ) );
}

void qRezy::showDock()
{
	if ( !m_app )
	{
		return;
	}

	if ( !m_dock )
	{
		// vzhled (qRezy/theme) – stylesheet celé aplikace + pás karet
		Theme::apply( Theme::current() );
		if ( !QSettings().contains( QStringLiteral( "qRezy/bgMode" ) ) )
		{
			Theme::applyBackground( Theme::BgGray, m_app ); // výchozí pozadí: lehká šedá (nesvítí jako bílé)
		}
		m_dock = new RezDock( m_app, m_app->getMainWindow() );
		m_app->getMainWindow()->addDockWidget( Qt::RightDockWidgetArea, m_dock );
		m_app->getMainWindow()->addToolBarBreak( Qt::TopToolBarArea );
		m_app->getMainWindow()->addToolBar( Qt::TopToolBarArea, m_dock->toolBar() );
		if ( QSettings().value( QStringLiteral( "qRezy/workMode" ), false ).toBool() )
		{
			m_dock->setWorkMode( true );
		}
	}

	m_dock->show();
	m_dock->raise();
	m_dock->toolBar()->show();
	m_dock->onSelectionChanged( m_app->getSelectedEntities() );
}
