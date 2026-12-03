/****************************************************
** COMP 530 A7 -- Stage 3 tests: memoization       **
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
**   studentUnitTestStage3          run all        **
**   studentUnitTestStage3 N        start from N   **
**   studentUnitTestStage3 N only   run N and stop **
****************************************************/

#include "QUnit.h"
#include "Queries.h"
#include "TestHelpers.h"
#include <iostream>
#include <map>
#include <set>
#include <tuple>
#include <vector>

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
		// E4 (three tables) with and without memoization must give the same cost.  Three tables
		// have 7 non-empty subsets, so a memoized optimizer makes 7 calls; brute force makes
		// calls (3) = 1 + 6 * (1 + 5) = 37 (Stage 1 test 16)
		cout << "TEST 1...E4 with and without memoization..." << flush;
		Optimized with (allTables, query ("E4").sql, true);
		Optimized without (allTables, query ("E4").sql, false);
		QUNIT_IS_TRUE (with.ok () && without.ok ());
		if (with.ok () && without.ok ()) {
			cout << with.calls << " calls with, " << without.calls << " without" << endl;
			QUNIT_IS_TRUE (closeEnough (with.cost, without.cost, 1e-6));
			QUNIT_IS_EQUAL (with.calls, 7L);
			QUNIT_IS_EQUAL (without.calls, 37L);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 2:
	{
		// every example query: the cost from Examples.sql both ways, the same join tree both
		// ways, and the memoized plan passes checkPlan.  E7 and J7 are not run without
		// memoization (calls (7) = 1149877 brute-force calls)
		cout << "TEST 2...same answer with and without memoization..." << endl;
		for (auto &q : allQueries ()) {
			cout << "    " << q.name << "..." << flush;
			Optimized with (allTables, q.sql, true);
			QUNIT_IS_TRUE (with.ok ());
			if (!with.ok ()) {
				cout << "could not optimize: " << with.error << endl;
				continue;
			}
			QUNIT_IS_TRUE (closeEnough (with.cost, q.cost, 1e-6));
			QUNIT_IS_TRUE (with.check (allTables));
			if (q.name == "E7" || q.name == "J7") {
				cout << "cost " << with.cost << ", expected " << q.cost << " (memoized only)" << endl;
				continue;
			}
			Optimized without (allTables, q.sql, false);
			QUNIT_IS_TRUE (without.ok ());
			if (without.ok ()) {
				cout << "costs " << with.cost << " and " << without.cost << ", expected " << q.cost << endl;
				QUNIT_IS_TRUE (closeEnough (without.cost, q.cost, 1e-6));
				QUNIT_IS_EQUAL (planShape (with.plan, allTables), planShape (without.plan, allTables));
			}
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 3:
	{
		// memoized, the key is the set of tables, and every non-empty subset of the FROM clause
		// is reached exactly once: 2^n - 1 calls for n tables
		cout << "TEST 3...memoized call counts..." << endl;
		vector <pair <string, long>> cases = {{"M6", 1}, {"M1", 3}, {"E4", 7}, {"J4", 7},
			{"M8", 15}, {"M9", 15}, {"E5", 31}, {"J5", 31}, {"E6", 63}, {"J6", 63}, {"E7", 127},
			{"J7", 127}};
		for (auto &c : cases) {
			Optimized o (allTables, query (c.first).sql, true);
			QUNIT_IS_TRUE (o.ok ());
			cout << "    " << c.first << ": " << o.calls << " calls, expected " << c.second << endl;
			QUNIT_IS_EQUAL (o.calls, c.second);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 4:
	{
		// brute force: calls (4) = 1 + 8 * (1 + 37) + 6 * (5 + 5) = 365;
		// calls (5) = 1 + 10 * (1 + 365) + 20 * (5 + 37) = 4501;
		// calls (6) = 1 + 12 * (1 + 4501) + 30 * (5 + 365) + 20 * (37 + 37) = 66605.
		// Memoized: 31 and 63.  So at least 10 times fewer for five tables, 100 for six
		cout << "TEST 4...memoization cuts calls 10x (five tables) and 100x (six)..." << endl;
		vector <tuple <string, long, long, long>> cases = {{"E5", 31, 4501, 10}, {"E6", 63, 66605, 100}};
		for (auto &c : cases) {
			Optimized with (allTables, query (get <0> (c)).sql, true);
			Optimized without (allTables, query (get <0> (c)).sql, false);
			QUNIT_IS_TRUE (with.ok () && without.ok ());
			cout << "    " << get <0> (c) << ": " << with.calls << " with, " << without.calls << " without" << endl;
			QUNIT_IS_EQUAL (with.calls, get <1> (c));
			QUNIT_IS_EQUAL (without.calls, get <2> (c));
			QUNIT_IS_TRUE (with.calls * get <3> (c) <= without.calls);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 5:
	{
		// E7, seven tables, memoized: at most 1,000 calls (2^7 - 1 = 127) and ten seconds
		cout << "TEST 5...E7 within budget..." << flush;
		Optimized o (allTables, query ("E7").sql, true);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << o.calls << " calls, " << o.seconds << " s, cost " << o.cost << ", expected "
				<< query ("E7").cost << endl;
			QUNIT_IS_TRUE (o.calls <= 1000);
			QUNIT_IS_TRUE (o.seconds <= 10);
			QUNIT_IS_TRUE (closeEnough (o.cost, query ("E7").cost, 1e-6));
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 6:
	{
		// M2 and M1 have the same set of tables {n, r} but different predicates.  If the memo
		// survived from M2, M1 would be answered with M2's plan, cost 51, in 0 calls
		cout << "TEST 6...memo cleared between queries..." << flush;
		Optimized m2 (allTables, query ("M2").sql, true);
		Optimized m1 (allTables, query ("M1").sql, true);
		Optimized m2Again (allTables, query ("M2").sql, true);
		QUNIT_IS_TRUE (m2.ok () && m1.ok () && m2Again.ok ());
		if (m2.ok () && m1.ok () && m2Again.ok ()) {
			cout << "costs " << m2.cost << ", " << m1.cost << ", " << m2Again.cost << ", expected 51, 155, 51" << endl;
			QUNIT_IS_TRUE (closeEnough (m2.cost, 51, 1e-6));
			QUNIT_IS_TRUE (closeEnough (m1.cost, 155, 1e-6));
			QUNIT_IS_TRUE (closeEnough (m2Again.cost, 51, 1e-6));
			QUNIT_IS_EQUAL (m1.calls, 3L);
			QUNIT_IS_EQUAL (m2Again.calls, 3L);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 7:
	{
		// one parsed E4, optimized three times on the same SFWQuery: memoized, memoized again,
		// then not.  A memo that outlived an optimization would give 0 calls the second time
		cout << "TEST 7...memo cleared between optimizations of one query..." << flush;
		Optimized o (allTables, query ("E4").sql, true);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			SFWQuery &q = o.stmt->getQuery ();
			SFWQuery :: resetNumCalls ();
			pair <LogicalOpPtr, double> again = o.stmt->optimizeQuery (allTables);
			long againCalls = SFWQuery :: getNumCalls ();
			q.setMemoization (false);
			SFWQuery :: resetNumCalls ();
			pair <LogicalOpPtr, double> off = o.stmt->optimizeQuery (allTables);
			long offCalls = SFWQuery :: getNumCalls ();
			cout << o.calls << ", " << againCalls << ", " << offCalls << " calls, expected 7, 7, 37" << endl;
			QUNIT_IS_EQUAL (o.calls, 7L);
			QUNIT_IS_EQUAL (againCalls, 7L);
			QUNIT_IS_EQUAL (offCalls, 37L);
			QUNIT_IS_TRUE (closeEnough (again.second, query ("E4").cost, 1e-6));
			QUNIT_IS_TRUE (closeEnough (off.second, query ("E4").cost, 1e-6));
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 8:
	{
		// M5, a self join, memoized: customer under two aliases is two different tables in the
		// key, so 3 calls, and both scans are in the plan
		cout << "TEST 8...self join, memoized..." << flush;
		Optimized with (allTables, query ("M5").sql, true);
		Optimized without (allTables, query ("M5").sql, false);
		QUNIT_IS_TRUE (with.ok () && without.ok ());
		if (with.ok () && without.ok ()) {
			cout << "cost " << with.cost << ", expected " << query ("M5").cost << endl;
			QUNIT_IS_TRUE (closeEnough (with.cost, query ("M5").cost, 1e-6));
			QUNIT_IS_TRUE (closeEnough (with.cost, without.cost, 1e-6));
			QUNIT_IS_EQUAL (with.calls, 3L);
			QUNIT_IS_TRUE (scanFor (with.plan, "c1") != nullptr);
			QUNIT_IS_TRUE (scanFor (with.plan, "c2") != nullptr);
			QUNIT_IS_EQUAL (planShape (with.plan, allTables), planShape (without.plan, allTables));
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 9:
	{
		// aliases a, b_c, a_b, c: joined with '_', the subsets {a, b_c} and {a_b, c} would both
		// spell a_b_c, and they cost differently ({a, b_c} has the selection on r_name).  The
		// memoized answer must match brute force, and the same query under plain aliases
		cout << "TEST 9...aliases with underscores..." << flush;
		string underscored = "select a.n_name, c.r_name from nation as a, region as b_c, nation as a_b, "
			"region as c where (a.n_regionkey = b_c.r_regionkey) and (a_b.n_regionkey = c.r_regionkey) "
			"and (b_c.r_name = \"AMERICA\")";
		string plain = "select x1.n_name, x4.r_name from nation as x1, region as x2, nation as x3, "
			"region as x4 where (x1.n_regionkey = x2.r_regionkey) and (x3.n_regionkey = x4.r_regionkey) "
			"and (x2.r_name = \"AMERICA\")";
		Optimized with (allTables, underscored, true);
		Optimized without (allTables, underscored, false);
		Optimized renamed (allTables, plain, true);
		QUNIT_IS_TRUE (with.ok () && without.ok () && renamed.ok ());
		if (!with.ok ())
			cout << "could not optimize: " << with.error << endl;
		if (with.ok () && without.ok () && renamed.ok ()) {
			cout << "costs " << with.cost << ", " << without.cost << ", " << renamed.cost << endl;
			QUNIT_IS_EQUAL (with.calls, 15L);
			QUNIT_IS_TRUE (closeEnough (with.cost, without.cost, 1e-6));
			QUNIT_IS_TRUE (closeEnough (with.cost, renamed.cost, 1e-6));
			QUNIT_IS_EQUAL (planShape (with.plan, allTables), planShape (without.plan, allTables));
			QUNIT_IS_TRUE (with.check (allTables));
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 10:
	{
		// a disjunction that mentions no table, memoized: scans 25 + 5, cross product 125, the
		// < divides by 3, so 30 + 125 / 3 (Stage 1 test 6), applied at the join, in 3 calls
		cout << "TEST 10...constant predicate, memoized..." << flush;
		string sql = "select n.n_name, r.r_name from nation as n, region as r where (1 < 2)";
		Optimized with (allTables, sql, true);
		Optimized without (allTables, sql, false);
		QUNIT_IS_TRUE (with.ok () && without.ok ());
		if (with.ok () && without.ok ()) {
			double expected = 30 + 125.0 / 3;
			cout << "cost " << with.cost << ", expected " << expected << endl;
			QUNIT_IS_TRUE (closeEnough (with.cost, expected, 1e-6));
			QUNIT_IS_TRUE (closeEnough (without.cost, expected, 1e-6));
			QUNIT_IS_EQUAL (with.calls, 3L);
			QUNIT_IS_TRUE (with.plan->isJoin ());
			if (with.plan->isJoin ())
				QUNIT_IS_EQUAL (with.plan->toJoin ()->getPredicates ().size (), (size_t) 1);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 11:
	{
		// no WHERE clause, memoized: M1 is a cross product, 25 + 5 + 125 = 155, in 3 calls;
		// M6 is one scan of region, 5 tuples, in 1 call
		cout << "TEST 11...no WHERE clause, memoized..." << endl;
		vector <tuple <string, double, long>> cases = {{"M1", 155, 3}, {"M6", 5, 1}};
		for (auto &c : cases) {
			Optimized with (allTables, query (get <0> (c)).sql, true);
			Optimized without (allTables, query (get <0> (c)).sql, false);
			QUNIT_IS_TRUE (with.ok () && without.ok ());
			if (with.ok () && without.ok ()) {
				cout << "    " << get <0> (c) << ": cost " << with.cost << ", expected " << get <1> (c)
					<< ", " << with.calls << " calls" << endl;
				QUNIT_IS_TRUE (closeEnough (with.cost, get <1> (c), 1e-6));
				QUNIT_IS_TRUE (closeEnough (without.cost, get <1> (c), 1e-6));
				QUNIT_IS_EQUAL (with.calls, get <2> (c));
			}
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	default:
		break;
	}

	return qunit.errors ();
}
