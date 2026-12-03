/****************************************************
** COMP 530 A7 -- Stage 2 tests: checkPlan         **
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
**   studentUnitTestStage2          run all        **
**   studentUnitTestStage2 N        start from N   **
**   studentUnitTestStage2 N only   run N and stop **
****************************************************/

// Plans built by hand use makeScan / makeJoin (TestHelpers.h), which compute each op's
// statistics with MyDB_Stats, so a damaged plan breaks only the rule the test is about.  The
// claimed cost of a hand-built plan is sumTupleCounts (plan) unless the test says otherwise.
// Predicates come from the query itself: preds[i] is the i-th entry of getAllPredicates ().

#include "QUnit.h"
#include "Queries.h"
#include "TestHelpers.h"
#include <iostream>
#include <map>
#include <set>

#define FALLTHROUGH_INTENDED do {} while (0)

static bool runOne = false;

static const string SQL_8A = "select n.n_name from nation as n, region as r where "
	"(n.n_regionkey = r.r_regionkey) and (r.r_name = n.n_name)";
static const string SQL_8B = "select n.n_name from nation as n, region as r where "
	"(r.r_name = n.n_name) and (n.n_regionkey = r.r_regionkey)";
static const string SQL_NO_TABLE = "select n.n_name, r.r_name from nation as n, region as r where (1 < 2)";
static const string SQL_COMMENT = "select n.n_comment from nation as n, region as r where "
	"(n.n_regionkey = r.r_regionkey)";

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
		// an example of the format: the plan the optimizer produces for E3 must be accepted,
		// and the same plan with a claimed cost that is off by one must be rejected
		cout << "TEST 1...E3 accepted, E3 with the wrong cost rejected..." << flush;
		Optimized o (allTables, query ("E3").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			bool good = o.check (allTables);
			bool bad = o.check (o.plan, o.cost + 1, allTables);
			cout << (good ? "accepted" : "REJECTED") << ", wrong cost " << (bad ? "ACCEPTED" : "rejected") << endl;
			QUNIT_IS_TRUE (good);
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 2:
	{
		// every plan the optimizer produces is accepted
		cout << "TEST 2...optimizer plans accepted..." << endl;
		vector <string> sqls;
		for (string name : {"E1", "E2", "E3", "E4", "E5", "E6", "J3", "J4", "J5", "J6",
			"M1", "M2", "M3", "M4", "M5", "M6", "M7", "M8", "M9"})
			sqls.push_back (query (name).sql);
		for (string s : {SQL_8A, SQL_8B, SQL_NO_TABLE, SQL_COMMENT})
			sqls.push_back (s);
		int i = 0;
		for (auto &sql : sqls) {
			Optimized o (allTables, sql);
			bool good = o.check (allTables);
			cout << "    query " << i++ << "..." << (good ? "accepted" : "REJECTED") << endl;
			QUNIT_IS_TRUE (good);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 3:
	{
		// a correct plan that is not optimal: M4 with n_name = "FRANCE" applied at the join.
		// Scans 25 + 10000; join on nationkey (10000 / 25) * (25 / 25) * 25 = 10000, then
		// n_name (V = 25) leaves 400.  Total 10425 (the optimal plan costs 10401)
		cout << "TEST 3...non-optimal plan accepted..." << flush;
		Optimized o (allTables, query ("M4").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			auto preds = o.stmt->getQuery ().getAllPredicates ();
			LogicalOpPtr s = makeScan (allTables, "supplier", "s", {}, {"s_s_name", "s_s_nationkey"});
			LogicalOpPtr n = makeScan (allTables, "nation", "n", {}, {"n_n_nationkey", "n_n_name"});
			LogicalOpPtr plan = makeJoin (s, n, {preds[0], preds[1]}, {"s_s_name"});
			QUNIT_IS_TRUE (closeEnough (sumTupleCounts (plan), 10425, 1e-6));
			bool good = o.check (plan, 10425, allTables);
			cout << (good ? "accepted" : "REJECTED") << endl;
			QUNIT_IS_TRUE (good);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 4:
	{
		// a self join built by hand: customer as c1 and as c2
		cout << "TEST 4...self join accepted..." << flush;
		Optimized o (allTables, query ("M5").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			auto preds = o.stmt->getQuery ().getAllPredicates ();
			LogicalOpPtr c1 = makeScan (allTables, "customer", "c1", {preds[1]}, {"c1_c_name", "c1_c_nationkey"});
			LogicalOpPtr c2 = makeScan (allTables, "customer", "c2", {}, {"c2_c_name", "c2_c_nationkey"});
			LogicalOpPtr plan = makeJoin (c1, c2, {preds[0]}, {"c1_c_name", "c2_c_name"});
			bool good = o.check (plan, sumTupleCounts (plan), allTables);
			cout << (good ? "accepted" : "REJECTED") << endl;
			QUNIT_IS_TRUE (good);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 5:
	{
		// M5 with both scans reading alias c1: c1 is scanned twice and c2 never
		cout << "TEST 5...same alias scanned twice rejected..." << flush;
		Optimized o (allTables, query ("M5").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			auto preds = o.stmt->getQuery ().getAllPredicates ();
			LogicalOpPtr a = makeScan (allTables, "customer", "c1", {preds[1]}, {"c1_c_name", "c1_c_nationkey"});
			LogicalOpPtr b = makeScan (allTables, "customer", "c1", {}, {"c1_c_name", "c1_c_nationkey"});
			LogicalOpPtr plan = makeJoin (a, b, {preds[0]}, {"c1_c_name"});
			bool bad = o.check (plan, sumTupleCounts (plan), allTables);
			cout << (bad ? "ACCEPTED" : "rejected") << endl;
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 6:
	{
		// M2 with the scan under alias n reading region, not nation
		cout << "TEST 6...alias on the wrong table rejected..." << flush;
		Optimized o (allTables, query ("M2").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			auto preds = o.stmt->getQuery ().getAllPredicates ();
			LogicalOpPtr n = makeScan (allTables, "region", "n", {}, {"n_r_name"});
			LogicalOpPtr r = makeScan (allTables, "region", "r", {preds[0]}, {"r_r_name"});
			LogicalOpPtr plan = makeJoin (n, r, {}, {"n_r_name", "r_r_name"});
			bool bad = o.check (plan, sumTupleCounts (plan), allTables);
			cout << (bad ? "ACCEPTED" : "rejected") << endl;
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 7:
	{
		// M2 with the region scan reading the un-aliased region table
		cout << "TEST 7...un-aliased scan rejected..." << flush;
		Optimized o (allTables, query ("M2").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			auto preds = o.stmt->getQuery ().getAllPredicates ();
			LogicalOpPtr n = makeScan (allTables, "nation", "n", {}, {"n_n_name"});
			LogicalOpPtr r = makeScanOf (allTables["region"], {preds[0]}, {"r_name"});
			LogicalOpPtr plan = makeJoin (n, r, {}, {"n_n_name", "r_name"});
			bool bad = o.check (plan, sumTupleCounts (plan), allTables);
			cout << (bad ? "ACCEPTED" : "rejected") << endl;
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 8:
	{
		// M1 whose plan scans only nation: region is never scanned
		cout << "TEST 8...missing scan rejected..." << flush;
		Optimized o (allTables, query ("M1").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			LogicalOpPtr plan = makeScan (allTables, "nation", "n", {}, {"n_n_name"});
			bool bad = o.check (plan, sumTupleCounts (plan), allTables);
			cout << (bad ? "ACCEPTED" : "rejected") << endl;
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 9:
	{
		// M2 with r_name = "AMERICA" applied nowhere
		cout << "TEST 9...dropped predicate rejected..." << flush;
		Optimized o (allTables, query ("M2").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			LogicalOpPtr n = makeScan (allTables, "nation", "n", {}, {"n_n_name"});
			LogicalOpPtr r = makeScan (allTables, "region", "r", {}, {"r_r_name"});
			LogicalOpPtr plan = makeJoin (n, r, {}, {"n_n_name", "r_r_name"});
			bool bad = o.check (plan, sumTupleCounts (plan), allTables);
			cout << (bad ? "ACCEPTED" : "rejected") << endl;
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 10:
	{
		// M2 with r_name = "AMERICA" applied both in the region scan and at the join
		cout << "TEST 10...predicate applied twice rejected..." << flush;
		Optimized o (allTables, query ("M2").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			auto preds = o.stmt->getQuery ().getAllPredicates ();
			LogicalOpPtr n = makeScan (allTables, "nation", "n", {}, {"n_n_name"});
			LogicalOpPtr r = makeScan (allTables, "region", "r", {preds[0]}, {"r_r_name"});
			LogicalOpPtr plan = makeJoin (n, r, {preds[0]}, {"n_n_name", "r_r_name"});
			bool bad = o.check (plan, sumTupleCounts (plan), allTables);
			cout << (bad ? "ACCEPTED" : "rejected") << endl;
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 11:
	{
		// M3 with the two-table OR applied in the nation scan, whose input does not contain r
		cout << "TEST 11...two-table predicate in a scan rejected..." << flush;
		Optimized o (allTables, query ("M3").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			auto preds = o.stmt->getQuery ().getAllPredicates ();
			LogicalOpPtr n = makeScan (allTables, "nation", "n", {preds[1]}, {"n_n_name", "n_n_regionkey"});
			LogicalOpPtr r = makeScan (allTables, "region", "r", {}, {"r_r_name", "r_r_regionkey"});
			LogicalOpPtr plan = makeJoin (n, r, {preds[0]}, {"n_n_name", "r_r_name"});
			bool bad = o.check (plan, sumTupleCounts (plan), allTables);
			cout << (bad ? "ACCEPTED" : "rejected") << endl;
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 12:
	{
		// predicates are matched by string: a plan for one parse of M3 is checked against a
		// second, separate parse, so no predicate object is shared
		cout << "TEST 12...plan from another parse accepted..." << flush;
		Optimized o1 (allTables, query ("M3").sql);
		Optimized o2 (allTables, query ("M3").sql);
		QUNIT_IS_TRUE (o1.ok () && o2.ok ());
		if (o1.ok () && o2.ok ()) {
			bool good = o1.check (o2.plan, o2.cost, allTables);
			cout << (good ? "accepted" : "REJECTED") << endl;
			QUNIT_IS_TRUE (good);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 13:
	{
		// M4 built by hand is accepted; with an extra attribute (n_n_comment) in the nation
		// scan's output it is rejected
		cout << "TEST 13...extra attribute rejected..." << flush;
		Optimized o (allTables, query ("M4").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			auto preds = o.stmt->getQuery ().getAllPredicates ();
			LogicalOpPtr s = makeScan (allTables, "supplier", "s", {}, {"s_s_name", "s_s_nationkey"});
			LogicalOpPtr n = makeScan (allTables, "nation", "n", {preds[1]}, {"n_n_nationkey"});
			LogicalOpPtr plan = makeJoin (s, n, {preds[0]}, {"s_s_name"});
			bool good = o.check (plan, sumTupleCounts (plan), allTables);
			LogicalOpPtr nBad = makeScan (allTables, "nation", "n", {preds[1]}, {"n_n_nationkey", "n_n_comment"});
			LogicalOpPtr badPlan = makeJoin (s, nBad, {preds[0]}, {"s_s_name"});
			bool bad = o.check (badPlan, sumTupleCounts (badPlan), allTables);
			cout << "correct " << (good ? "accepted" : "REJECTED") << ", damaged "
				<< (bad ? "ACCEPTED" : "rejected") << endl;
			QUNIT_IS_TRUE (good);
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 14:
	{
		// M4 with s_s_nationkey, which the join needs, missing from the supplier scan
		cout << "TEST 14...attribute needed by the join missing rejected..." << flush;
		Optimized o (allTables, query ("M4").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			auto preds = o.stmt->getQuery ().getAllPredicates ();
			LogicalOpPtr s = makeScan (allTables, "supplier", "s", {}, {"s_s_name"});
			LogicalOpPtr n = makeScan (allTables, "nation", "n", {preds[1]}, {"n_n_nationkey"});
			LogicalOpPtr plan = makeJoin (s, n, {preds[0]}, {"s_s_name"});
			bool bad = o.check (plan, sumTupleCounts (plan), allTables);
			cout << (bad ? "ACCEPTED" : "rejected") << endl;
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 15:
	{
		// M4 with s_s_name, which the SELECT needs, missing from the root
		cout << "TEST 15...SELECT attribute missing at the root rejected..." << flush;
		Optimized o (allTables, query ("M4").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			auto preds = o.stmt->getQuery ().getAllPredicates ();
			LogicalOpPtr s = makeScan (allTables, "supplier", "s", {}, {"s_s_name", "s_s_nationkey"});
			LogicalOpPtr n = makeScan (allTables, "nation", "n", {preds[1]}, {"n_n_nationkey"});
			LogicalOpPtr plan = makeJoin (s, n, {preds[0]}, {});
			bool bad = o.check (plan, sumTupleCounts (plan), allTables);
			cout << (bad ? "ACCEPTED" : "rejected") << endl;
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 16:
	{
		// M2 with the region scan's statistics computed without its predicate (5 tuples, not
		// 1); the join's statistics are computed from those, and the cost made to match
		cout << "TEST 16...wrong scan statistics rejected..." << flush;
		Optimized o (allTables, query ("M2").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			auto preds = o.stmt->getQuery ().getAllPredicates ();
			LogicalOpPtr n = makeScan (allTables, "nation", "n", {}, {"n_n_name"});
			LogicalOpPtr r = makeScan (allTables, "region", "r", {preds[0]}, {"r_r_name"});
			vector <ExprTreePtr> none;
			MyDB_StatsPtr wrong = make_shared <MyDB_Stats> (allTables["region"]->alias ("r"))->costSelection (none);
			LogicalOpPtr rBad = withStats (r, wrong);
			LogicalOpPtr plan = makeJoin (n, rBad, {}, {"n_n_name", "r_r_name"});
			bool bad = o.check (plan, sumTupleCounts (plan), allTables);
			cout << (bad ? "ACCEPTED" : "rejected") << endl;
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 17:
	{
		// the join for 8a built by hand is accepted (join 5 tuples); with the join's statistics
		// computed from 8b's predicate order (1 tuple), and the cost made to match, rejected
		cout << "TEST 17...join statistics from the wrong order rejected..." << flush;
		Optimized o (allTables, SQL_8A);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			auto preds = o.stmt->getQuery ().getAllPredicates ();
			LogicalOpPtr n = makeScan (allTables, "nation", "n", {}, {"n_n_name", "n_n_regionkey"});
			LogicalOpPtr r = makeScan (allTables, "region", "r", {}, {"r_r_regionkey", "r_r_name"});
			LogicalOpPtr plan = makeJoin (n, r, {preds[0], preds[1]}, {"n_n_name"});
			QUNIT_IS_TRUE (closeEnough (plan->getStats ()->getTupleCount (), 5, 1e-6));
			bool good = o.check (plan, sumTupleCounts (plan), allTables);
			vector <ExprTreePtr> reversed = {preds[1], preds[0]};
			MyDB_StatsPtr wrong = n->getStats ()->costJoin (reversed, r->getStats ());
			QUNIT_IS_TRUE (closeEnough (wrong->getTupleCount (), 1, 1e-6));
			LogicalOpPtr badPlan = withStats (plan, wrong);
			bool bad = o.check (badPlan, sumTupleCounts (badPlan), allTables);
			cout << "correct " << (good ? "accepted" : "REJECTED") << ", damaged "
				<< (bad ? "ACCEPTED" : "rejected") << endl;
			QUNIT_IS_TRUE (good);
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 18:
	{
		// tolerance (1e-10, relative): the cost of the (1 < 2) query is 30 + 125 / 3, which
		// involves the inexact fraction 1/3.  Claimed as 30 + 125.0 / 3 it is accepted; claimed as
		// 71.6666667 (about 4.7e-10 off, relative) or 71.8 it is rejected
		cout << "TEST 18...tolerance..." << flush;
		Optimized o (allTables, SQL_NO_TABLE);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			bool good = o.check (o.plan, 30 + 125.0 / 3, allTables);
			bool rounded = o.check (o.plan, 71.6666667, allTables);
			bool bad = o.check (o.plan, 71.8, allTables);
			cout << "30 + 125 / 3 " << (good ? "accepted" : "REJECTED") << ", 71.6666667 "
				<< (rounded ? "ACCEPTED" : "rejected") << ", 71.8 "
				<< (bad ? "ACCEPTED" : "rejected") << endl;
			QUNIT_IS_TRUE (good);
			QUNIT_IS_TRUE (!rounded);
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 19:
	{
		// a null plan
		cout << "TEST 19...null plan rejected..." << flush;
		Optimized o (allTables, query ("M6").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			bool bad = o.check (nullptr, 0, allTables);
			cout << (bad ? "ACCEPTED" : "rejected") << endl;
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	default:
		break;
	}

	return qunit.errors ();
}
