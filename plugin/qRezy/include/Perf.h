#pragma once

// Měření času (jen pro ladění): proměnná prostředí QREZY_TIMING → výpis do stderr;
// F12 v okně kresby → souhrnné měření plynulosti (PerfStats) → konzole CloudCompare + schránka
#include <QElapsedTimer>
#include <QtGlobal>

#include <cstdio>
#include <map>
#include <string>

struct PerfStats
{
	struct Acc
	{
		long long n = 0;
		double sum = 0.0;
		double max = 0.0;
	};
	static bool& on()
	{
		static bool o = false;
		return o;
	}
	static std::map<std::string, Acc>& data()
	{
		static std::map<std::string, Acc> d;
		return d;
	}
	static void add( const char* name, double ms )
	{
		Acc& a = data()[name];
		++a.n;
		a.sum += ms;
		if ( ms > a.max )
		{
			a.max = ms;
		}
	}
};

struct PerfScope
{
	explicit PerfScope( const char* name )
		: m_name( name )
	{
		m_active = envOn() || PerfStats::on();
		if ( m_active )
		{
			m_t.start();
		}
	}
	~PerfScope()
	{
		if ( !m_active )
		{
			return;
		}
		const double ms = static_cast<double>( m_t.nsecsElapsed() ) / 1e6;
		if ( PerfStats::on() )
		{
			PerfStats::add( m_name, ms );
		}
		if ( envOn() )
		{
			std::fprintf( stderr, "[perf] %-28s %8.2f ms\n", m_name, ms );
			std::fflush( stderr );
		}
	}
	static bool envOn()
	{
		static const bool e = qEnvironmentVariableIsSet( "QREZY_TIMING" );
		return e;
	}
	static bool enabled()
	{
		return envOn() || PerfStats::on();
	}

private:
	const char* m_name;
	bool m_active = false;
	QElapsedTimer m_t;
};
