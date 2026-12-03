/****************************************************
** COMP 530 A7 -- Stage 1 tests: the optimizer     **
**                                                 **
** This file is yours (well, your AI's).  Rules:   **
**  - every test is a case in the switch below,    **
**    numbered from 1, each ending in              **
**    FALLTHROUGH_INTENDED; if (runOne) break;     **
**  - every test prints "TEST N..." first and can  **
**    run on its own                               **
**  - expected costs come from Examples.sql (or    **
**    Queries.h), from arithmetic you can check by **
**    hand on the catalog's statistics, or from    **
**    comparing two ways of writing the same       **
**    query; never from running the code under     **
**    test and pasting what it printed             **
**  - helpers go in headers/TestHelpers.h or a new **
**    header under headers/; test code goes only   **
**    in this file                                 **
**                                                 **
**   studentUnitTestStage1          run all        **
**   studentUnitTestStage1 N        start from N   **
**   studentUnitTestStage1 N only   run N and stop **
****************************************************/

// Hand arithmetic below uses the statistics in Build/bin/myCat:
//   nation:   25 tuples; V(n_nationkey) = 25, V(n_name) = 25, V(n_regionkey) = 5, V(n_comment) = 25
//   region:    5 tuples; V = 5 for every attribute
//   supplier: 10000 tuples; V(s_nationkey) = 25

#include "QUnit.h"
#include "Queries.h"
#include "TestHelpers.h"
#include <iostream>
#include <map>
#include <set>

#define FALLTHROUGH_INTENDED do {} while (0)

static bool runOne = false;

int main (int argc, char *argv[]) {
	int start = 1;
	if (argc > 1 && argv[1][0] >= '0' && argv[1][0] <= '9') {
		start = atoi (argv[1]);
	}
	if (argc > 2 && string (argv[2]) == "only") {
		runOne = true;
		cout << "running only test " << start << endl;
	} else {
		cout << "start from test " << start << endl;
	}

	QUnit::UnitTest qunit (cerr, QUnit::normal);
	map <string, MyDB_TablePtr> allTables = loadCatalog ("myCat");

	switch (start) {

	case 1:
	{
		// an example of the format: a one-table query with a GROUP BY.  The expected cost is
		// the one in Examples.sql.  A correct plan is a single table scan, so we also look at
		// the shape of the plan and at the number of tuples it says it returns
		cout << "TEST 1...E2..." << flush;
		Optimized o (allTables, query ("E2").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected " << query ("E2").cost << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, query ("E2").cost, 1e-6));
			QUNIT_IS_TRUE (o.plan->isTableScan ());
			QUNIT_IS_TRUE (closeEnough (o.plan->getStats ()->getTupleCount (), o.cost, 1e-6));
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 2:
	{
		// one table, no WHERE clause: the CNF is empty.  The scan returns all 5 tuples of
		// region, applies no predicate, and outputs only r_r_name (the SELECT attribute)
		cout << "TEST 2...M6, empty CNF..." << flush;
		Optimized o (allTables, query ("M6").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected 5" << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, 5, 1e-6));
			QUNIT_IS_TRUE (o.plan->isTableScan ());
			if (o.plan->isTableScan ()) {
				QUNIT_IS_EQUAL (o.plan->toTableScan ()->getPredicates ().size (), (size_t) 0);
				QUNIT_IS_TRUE (outputAtts (o.plan.get ()) == set <string> ({"r_r_name"}));
			}
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 3:
	{
		// one table, three selections: all three are applied by the one scan
		cout << "TEST 3...E1, several selections..." << flush;
		Optimized o (allTables, query ("E1").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected " << query ("E1").cost << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, query ("E1").cost, 1e-6));
			QUNIT_IS_TRUE (o.plan->isTableScan ());
			if (o.plan->isTableScan ())
				QUNIT_IS_EQUAL (o.plan->toTableScan ()->getPredicates ().size (), (size_t) 3);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 4:
	{
		// two tables, no predicate at all: a cross product.  25 + 5 + 25 * 5 = 155
		cout << "TEST 4...M1, cross product..." << flush;
		Optimized o (allTables, query ("M1").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected 155" << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, 155, 1e-6));
			QUNIT_IS_TRUE (o.plan->isJoin ());
			if (o.plan->isJoin ()) {
				LogicalJoin *j = o.plan->toJoin ();
				QUNIT_IS_EQUAL (j->getPredicates ().size (), (size_t) 0);
				QUNIT_IS_TRUE (j->getLeftInput ()->isTableScan ());
				QUNIT_IS_TRUE (j->getRightInput ()->isTableScan ());
			}
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 5:
	{
		// a one-table selection under a cross product is pushed into that table's scan:
		// region scan 5 / V(r_name) = 1; nation scan 25; join 25 * 1 = 25.  Total 51
		cout << "TEST 5...M2, selection pushed down..." << flush;
		Optimized o (allTables, query ("M2").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected 51" << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, 51, 1e-6));
			QUNIT_IS_TRUE (o.plan->isJoin ());
			if (o.plan->isJoin ())
				QUNIT_IS_EQUAL (o.plan->toJoin ()->getPredicates ().size (), (size_t) 0);
			LogicalTableScan *r = scanFor (o.plan, "r");
			LogicalTableScan *n = scanFor (o.plan, "n");
			QUNIT_IS_TRUE (r != nullptr && n != nullptr);
			if (r != nullptr && n != nullptr) {
				QUNIT_IS_EQUAL (r->getPredicates ().size (), (size_t) 1);
				QUNIT_IS_EQUAL (n->getPredicates ().size (), (size_t) 0);
			}
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 6:
	{
		// a disjunction that mentions no table goes to topCNF, so it is applied at the join:
		// scans 25 + 5; the join is a cross product (no equality), 125, then the < divides by
		// 3: 125 / 3.  Total 30 + 125 / 3.  (Pushed into the nation scan, it would cost 55)
		cout << "TEST 6...predicate with no table goes to the top..." << flush;
		Optimized o (allTables, "select n.n_name, r.r_name from nation as n, region as r where (1 < 2)");
		QUNIT_IS_TRUE (o.ok ());
		if (!o.ok ())
			cout << "could not optimize: " << o.error << endl;
		if (o.ok ()) {
			double expected = 30 + 125.0 / 3;
			cout << "cost " << o.cost << ", expected " << expected << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, expected, 1e-6));
			QUNIT_IS_TRUE (o.plan->isJoin ());
			if (o.plan->isJoin ())
				QUNIT_IS_EQUAL (o.plan->toJoin ()->getPredicates ().size (), (size_t) 1);
			vector <LogicalTableScan *> scans;
			collectScans (o.plan, scans);
			for (auto s : scans)
				QUNIT_IS_EQUAL (s->getPredicates ().size (), (size_t) 0);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 7:
	{
		// a disjunction over two tables cannot be pushed down: scans 25 + 5; join on
		// regionkey (25 / 5) * (5 / 5) * 5 = 25; then the OR (costed by its last
		// comparison, r_name = "AMERICA") divides by V(r_name) = 5: 5.  Total 35
		cout << "TEST 7...M3, two-table disjunction stays at the join..." << flush;
		Optimized o (allTables, query ("M3").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected 35" << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, 35, 1e-6));
			QUNIT_IS_TRUE (o.plan->isJoin ());
			if (o.plan->isJoin ())
				QUNIT_IS_EQUAL (o.plan->toJoin ()->getPredicates ().size (), (size_t) 2);
			vector <LogicalTableScan *> scans;
			collectScans (o.plan, scans);
			for (auto s : scans)
				QUNIT_IS_EQUAL (s->getPredicates ().size (), (size_t) 0);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 8:
	{
		// the order of the CNF is preserved, since costJoin joins on the first equality and
		// costs the rest as selections.
		//  (a) regionkey first: join (25 / 5) * (5 / 5) * 5 = 25; then r_name = n_name is a
		//      selection on r_r_name, V = 5: 25 / 5 = 5.  Total 25 + 5 + 5 = 35
		//  (b) name first: join (5 / 5) * (25 / 25) * 5 = 5; then n_regionkey = r_regionkey
		//      is a selection on n_n_regionkey, V = 5: 5 / 5 = 1.  Total 25 + 5 + 1 = 31
		cout << "TEST 8...CNF order is preserved..." << flush;
		Optimized a (allTables, "select n.n_name from nation as n, region as r where "
			"(n.n_regionkey = r.r_regionkey) and (r.r_name = n.n_name)");
		Optimized b (allTables, "select n.n_name from nation as n, region as r where "
			"(r.r_name = n.n_name) and (n.n_regionkey = r.r_regionkey)");
		QUNIT_IS_TRUE (a.ok ());
		QUNIT_IS_TRUE (b.ok ());
		if (a.ok () && b.ok ()) {
			cout << "costs " << a.cost << " and " << b.cost << ", expected 35 and 31" << endl;
			QUNIT_IS_TRUE (closeEnough (a.cost, 35, 1e-6));
			QUNIT_IS_TRUE (closeEnough (b.cost, 31, 1e-6));
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 9:
	{
		// a table used only in the WHERE clause: n_name is applied in nation's scan and is
		// needed nowhere above it, so that scan outputs only n_n_nationkey.  Nation scan
		// 25 / 25 = 1; supplier scan 10000; join (10000 / 25) * (1 / 1) * 1 = 400.  Total 10401
		cout << "TEST 9...M4, WHERE-only attributes..." << flush;
		Optimized o (allTables, query ("M4").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected 10401" << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, 10401, 1e-6));
			LogicalTableScan *n = scanFor (o.plan, "n");
			LogicalTableScan *s = scanFor (o.plan, "s");
			QUNIT_IS_TRUE (n != nullptr && s != nullptr);
			if (n != nullptr && s != nullptr) {
				QUNIT_IS_TRUE (outputAtts (n) == set <string> ({"n_n_nationkey"}));
				QUNIT_IS_TRUE (outputAtts (s) == set <string> ({"s_s_name", "s_s_nationkey"}));
			}
			QUNIT_IS_TRUE (outputAtts (o.plan.get ()) == set <string> ({"s_s_name"}));
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 10:
	{
		// a selected attribute that is in no disjunction: n_comment passes through the
		// nation scan to the top; region outputs only the join attribute.  Scans 25 + 5;
		// join (25 / 5) * (5 / 5) * 5 = 25.  Total 55
		cout << "TEST 10...SELECT attribute in no disjunction..." << flush;
		Optimized o (allTables, "select n.n_comment from nation as n, region as r where "
			"(n.n_regionkey = r.r_regionkey)");
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected 55" << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, 55, 1e-6));
			LogicalTableScan *n = scanFor (o.plan, "n");
			LogicalTableScan *r = scanFor (o.plan, "r");
			QUNIT_IS_TRUE (n != nullptr && r != nullptr);
			if (n != nullptr && r != nullptr) {
				QUNIT_IS_TRUE (outputAtts (r) == set <string> ({"r_r_regionkey"}));
				QUNIT_IS_TRUE (outputAtts (n) == set <string> ({"n_n_comment", "n_n_regionkey"}));
			}
			QUNIT_IS_TRUE (outputAtts (o.plan.get ()) == set <string> ({"n_n_comment"}));
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 11:
	{
		// a self join: customer under two aliases, scanned once each
		cout << "TEST 11...M5, self join..." << flush;
		Optimized o (allTables, query ("M5").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected " << query ("M5").cost << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, query ("M5").cost, 1e-6));
			vector <LogicalTableScan *> scans;
			collectScans (o.plan, scans);
			QUNIT_IS_EQUAL (scans.size (), (size_t) 2);
			QUNIT_IS_TRUE (scanFor (o.plan, "c1") != nullptr);
			QUNIT_IS_TRUE (scanFor (o.plan, "c2") != nullptr);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 12:
	{
		// multi-table example costs, from Examples.sql
		cout << "TEST 12...multi-table examples..." << endl;
		for (string name : {"E3", "E4", "E5", "E6", "M7", "M8"}) {
			cout << "    " << name << "..." << flush;
			Optimized o (allTables, query (name).sql);
			QUNIT_IS_TRUE (o.ok ());
			if (o.ok ()) {
				cout << "cost " << o.cost << ", expected " << query (name).cost << endl;
				QUNIT_IS_TRUE (closeEnough (o.cost, query (name).cost, 1e-6));
			} else {
				cout << "could not optimize: " << o.error << endl;
			}
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 13:
	{
		// JOIN ... ON gives the same cost as the comma form of the same query
		cout << "TEST 13...JOIN ... ON matches the comma form..." << endl;
		vector <pair <string, string>> pairs = {{"J3", "E3"}, {"J4", "E4"}, {"J5", "E5"},
			{"J6", "E6"}, {"M9", "M8"}};
		for (auto &p : pairs) {
			cout << "    " << p.first << " vs " << p.second << "..." << flush;
			Optimized j (allTables, query (p.first).sql);
			Optimized e (allTables, query (p.second).sql);
			QUNIT_IS_TRUE (j.ok () && e.ok ());
			if (j.ok () && e.ok ()) {
				cout << "costs " << j.cost << " and " << e.cost << endl;
				QUNIT_IS_TRUE (closeEnough (j.cost, e.cost, 1e-6));
				QUNIT_IS_TRUE (closeEnough (j.cost, query (p.first).cost, 1e-6));
			}
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 14:
	{
		// the best plan for M8 is bushy: (part JOIN partsupp) JOIN (supplier JOIN nation)
		cout << "TEST 14...M8 is bushy..." << flush;
		Optimized o (allTables, query ("M8").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			bool bushy = o.plan->isJoin () && o.plan->toJoin ()->getLeftInput ()->isJoin () &&
				o.plan->toJoin ()->getRightInput ()->isJoin ();
			cout << (bushy ? "bushy" : "NOT bushy") << endl;
			QUNIT_IS_TRUE (bushy);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 15:
	{
		// bookkeeping, over every query above: the cost is the sum of the tuple counts of
		// every op; every alias in the FROM clause is scanned exactly once; and every output
		// table in a plan has its own name
		cout << "TEST 15...cost bookkeeping..." << endl;
		vector <string> sqls;
		for (string name : {"E1", "E2", "E3", "E4", "E5", "E6", "J3", "J4", "J5", "J6",
			"M1", "M2", "M3", "M4", "M5", "M6", "M7", "M8", "M9"})
			sqls.push_back (query (name).sql);
		sqls.push_back ("select n.n_name, r.r_name from nation as n, region as r where (1 < 2)");
		sqls.push_back ("select n.n_name from nation as n, region as r where "
			"(n.n_regionkey = r.r_regionkey) and (r.r_name = n.n_name)");
		sqls.push_back ("select n.n_name from nation as n, region as r where "
			"(r.r_name = n.n_name) and (n.n_regionkey = r.r_regionkey)");
		sqls.push_back ("select n.n_comment from nation as n, region as r where "
			"(n.n_regionkey = r.r_regionkey)");
		int i = 0;
		for (auto &sql : sqls) {
			cout << "    query " << i++ << "..." << flush;
			Optimized o (allTables, sql);
			QUNIT_IS_TRUE (o.ok ());
			if (!o.ok ()) {
				cout << "could not optimize: " << o.error << endl;
				continue;
			}
			bool sumOK = closeEnough (sumTupleCounts (o.plan), o.cost, 1e-6);
			QUNIT_IS_TRUE (sumOK);

			multiset <string> scanned, expected;
			vector <LogicalTableScan *> scans;
			collectScans (o.plan, scans);
			for (auto s : scans)
				scanned.insert (scanAlias (s));
			for (auto &t : o.stmt->getQuery ().getTables ())
				expected.insert (t.second);
			bool scansOK = (scanned == expected);
			QUNIT_IS_TRUE (scansOK);

			vector <string> names;
			collectOutputNames (o.plan, names);
			bool namesOK = (set <string> (names.begin (), names.end ()).size () == names.size ());
			QUNIT_IS_TRUE (namesOK);

			cout << (sumOK ? "sum ok, " : "sum WRONG, ") << (scansOK ? "scans ok, " : "scans WRONG, ")
				<< (namesOK ? "names ok" : "names WRONG") << endl;
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 16:
	{
		// brute force, memoization off: calls (1) = 1, and calls (n) = 1 + the sum, over every
		// non-empty proper subset as the left, of calls (|left|) + calls (|right|).
		// calls (2) = 1 + 2 * (1 + 1) = 5;  calls (3) = 1 + 6 * (1 + 5) = 37
		cout << "TEST 16...call counts..." << endl;
		vector <pair <string, long>> cases = {{"M6", 1}, {"M1", 5}, {"E4", 37}};
		for (auto &c : cases) {
			Optimized o (allTables, query (c.first).sql, false);
			QUNIT_IS_TRUE (o.ok ());
			cout << "    " << c.first << ": " << o.calls << " calls, expected " << c.second << endl;
			QUNIT_IS_EQUAL (o.calls, c.second);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	default:
		break;
	}

	return qunit.errors ();
}
