// Knowledge Bank test: create_dict_entry, remove_dict_entry, executeBFS
// and read_from_recall_new.
//
// Linux / macOS:
//   g++ -std=c++17 -D__int32=int "-D__int64=long long" -o kb_test tests/knowledge_bank_test.cpp && ./kb_test
// Windows (Visual Studio command prompt):
//   cl /std:c++17 /EHsc tests\knowledge_bank_test.cpp && knowledge_bank_test
#define RZNAI_AGI_NO_MAIN
#include "../RZNAI_AGI.cpp"

#include <cstdio>
#include <map>
#include <queue>
#include <random>
#include <utility>
#include <vector>

static int failures = 0;
static void check(bool ok, const char* what) {
    if (ok) return;
    if (++failures <= 20) std::printf("FAILED: %s\n", what);
}

typedef std::pair<__int32, __int32> Key;            // state, action
typedef std::map<Key, __int32> Ref;                 // what the bank should hold

// a bank with a prime of its own, in an AGI_Sys that holds only what executeBFS reads
struct Bank {
    AGI_Sys s = AGI_Sys();
    __int32 goal = 0;
    explicit Bank(__int32 prime) { s.kbpsz = prime; s.Knowledge_Bank = create_dict(prime); s.rewards = &goal; }
    ~Bank() {
        for (__int32 b = 0; b < s.kbpsz; b++)
            for (Dict_Entry* p = s.Knowledge_Bank[b]; p != 0;) { Dict_Entry* n = p->next; delete p; p = n; }
        delete[] s.Knowledge_Bank;
    }
    void learn(__int32 st, __int32 a, __int32 v) { create_dict_entry(s.Knowledge_Bank, s.kbpsz, st, a, v); }
    void forget(__int32 st, __int32 a) { remove_dict_entry(s.Knowledge_Bank, s.kbpsz, st, a); }

    // every entry in order; false if a chain is unsorted, repeats a pair or is in the wrong bucket
    bool read(Ref& out) const {
        bool ok = true;
        for (__int32 b = 0; b < s.kbpsz; b++)
            for (const Dict_Entry* p = s.Knowledge_Bank[b]->next; p != 0; p = p->next) {
                const Key k(p->init_state, p->action_out);
                ok = ok && kb_bucket(p->init_state, s.kbpsz) == b;
                ok = ok && (p->next == 0 || k < Key(p->next->init_state, p->next->action_out));
                ok = ok && out.insert(std::make_pair(k, p->vect_state)).second;
            }
        return ok;
    }
    bool holds(const Ref& want) const { Ref got; return read(got) && got == want; }
    // the path from cur to g has these states
    bool path(__int32 cur, __int32 g, const std::vector<__int32>& want) {
        goal = g;
        __int32* r = executeBFS(&s, cur, true, 0);
        bool ok = true;
        for (size_t i = 0; i < want.size() && ok; i++) ok = r[i] == want[i];
        delete[] r;
        return ok;
    }
};

static std::vector<__int32> ref_path(const Ref& g, __int32 cur, __int32 goal) {
    std::map<__int32, __int32> par;
    std::queue<__int32> q;
    par[cur] = cur;
    q.push(cur);
    while (!q.empty() && !par.count(goal)) {
        const __int32 n = q.front();
        q.pop();
        for (Ref::const_iterator it = g.lower_bound(Key(n, -2147483647 - 1)); it != g.end() && it->first.first == n; ++it)
            if (par.insert(std::make_pair(it->second, n)).second) q.push(it->second);
    }
    std::vector<__int32> p(1, goal);
    if (par.count(goal))
        while (p.front() != cur) p.insert(p.begin(), par[p.front()]);
    return p;
}

int main() {
    {   // states 7 and 14 share a bucket; 7's entries must stay together
        Bank b(7);
        b.learn(7, 1, 100); b.learn(14, 1, 200); b.learn(7, 2, 300);
        check(b.holds(Ref{{{7, 1}, 100}, {{7, 2}, 300}, {{14, 1}, 200}}), "states that share a bucket stay in order");
        check(b.path(7, 300, {7, 300}), "search sees every action of a state that shares a bucket");
        b.learn(7, 2, 301);
        check(b.holds(Ref{{{7, 1}, 100}, {{7, 2}, 301}, {{14, 1}, 200}}), "learning a pair again replaces it");
    }
    {   // state 0, action 0 looks like the placeholder
        Bank b(7);
        b.learn(0, 0, 5);
        check(b.path(0, 5, {0, 5}), "state 0, action 0 can be found");
        b.forget(0, 0);
        check(b.holds(Ref()), "state 0, action 0 can be removed");
    }
    {   // removal: first, middle, last, only, absent
        Bank b(7);
        b.learn(7, 1, 1); b.learn(7, 2, 2); b.learn(7, 3, 3); b.learn(14, 2, 4);
        b.forget(7, 2);
        check(b.holds(Ref{{{7, 1}, 1}, {{7, 3}, 3}, {{14, 2}, 4}}), "remove from the middle");
        b.forget(7, 1); b.forget(14, 2); b.forget(21, 9); b.forget(3, 3);
        check(b.holds(Ref{{{7, 3}, 3}}), "remove first and last; removing what is absent does nothing");
        b.forget(7, 3);
        check(b.holds(Ref()), "remove the only entry");
    }

    for (int rw = 0; rw < 2; rw++) {   // recall along the path 5 -> 6 -> 7, for a reward and for a disincentive
        AGI_Sys* s = instantiate();
        const __int32 P = s->kbpsz;
        create_dict_entry(s->Knowledge_Bank, P, 5, 1, 6);
        create_dict_entry(s->Knowledge_Bank, P, 6, 1, 7);
        create_dict_entry(s->Knowledge_Bank, P, 5 + P, 1, 999);      // another state in 5's bucket
        s->Current_Input = 5 << (s->sensory_bits + 1);
        if (rw) simp_vector_append(&s->rewards, &s->rwtop, &s->rwcap, 7);
        else simp_vector_append(&s->dsnctvs, &s->dvtop, &s->dvcap, 7);
        check(read_from_recall_new(s, 5, 1, rw != 0) == ((6 << 2) | (rw << 1) | 1), "recall of a known action");
        check(read_from_recall_new(s, 5, 2, rw != 0) == 0, "recall of an action never tried finds nothing");
    }

    // random banks against std::map
    std::mt19937 rng(1);
    long ops = 0, searches = 0, found = 0;
    const __int32 primes[] = {1, 2, 7, 31, 257};
    for (int r = 0; r < 300; r++) {
        Bank b(primes[rng() % 5]);
        Ref ref;
        std::vector<__int32> st;
        st.push_back(-2147483647 - 1);
        st.push_back(0);
        const size_t n = 3 + rng() % 60;
        while (st.size() < n) st.push_back(rng() % 2 ? (__int32)(rng() % 200) - 100 : (__int32)rng());
        for (int i = 0; i < 300; i++, ops++) {
            const __int32 s = st[rng() % n], a = (__int32)(rng() % 5) - 1, v = st[rng() % n];
            if (rng() % 4 == 0) { b.forget(s, a); ref.erase(Key(s, a)); }
            else { b.learn(s, a, v); ref[Key(s, a)] = v; }
        }
        check(b.holds(ref), "random bank");
        for (int i = 0; i < 20; i++, searches++) {
            const __int32 s = st[rng() % n], g = st[rng() % n];
            const std::vector<__int32> want = ref_path(ref, s, g);
            found += want.size() > 1;
            check(b.path(s, g, want), "random search");
        }
    }
    std::printf("%ld random operations, %ld searches (%ld with a path)\n", ops, searches, found);
    if (failures) std::printf("%d checks FAILED\n", failures);
    else std::printf("ALL KNOWLEDGE BANK TESTS PASSED\n");
    return failures ? 1 : 0;
}
