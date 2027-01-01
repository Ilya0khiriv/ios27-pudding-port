
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include <string.h>
#define HAKIOS_QRTR_MAX 8192
#define tell printf
#define sleep_ms(x) ((void)0)
#define PE_parse_boot_argn(a,b,c) ((void)0)
static unsigned map_caps,map_step,map_pair,map_primary,sim_secondary_gw,card_answers,prov2_sent,prov2_result,prov2_error;
static unsigned uim_node=1,uim_port_number=2,uim_port=3,scenario,pair,gw[2],writes,changes;
static bool option(const char *s){return scenario!=9 && !strcmp(s,"modem_data_off");}
static int qrtr_send(unsigned,unsigned,unsigned,const uint8_t*,size_t);
static const uint8_t *
qmi_tlv(const uint8_t *m, size_t length, uint8_t type, uint16_t *size)
{
	for (size_t at = 7; at + 3 <= length;) {
		uint16_t n = (uint16_t)(m[at + 1] | m[at + 2] << 8);

		if (at + 3 + n > length) {
			return NULL;
		}
		if (m[at] == type) {
			*size = n;
			return m + at + 3;
		}
		at += 3 + n;
	}
	return NULL;
}

static uint32_t
le32(const uint8_t *p)
{
	return (uint32_t)(p[0] | p[1] << 8 | p[2] << 16 | p[3] << 24);
}

/* modem_map=1 inspect, 2 request [2,1], 3 restore [1,2], 4 verify [2,1] with data allowed.
 * Only sim_probe's thread waits. QRTR RX publishes one correlated reply. */
static unsigned map_pending, map_seq, map_node, map_port;
static uint8_t map_reply[HAKIOS_QRTR_MAX];
static size_t map_size;
static unsigned map_mode(void)
{
	uint32_t n = 0;
	PE_parse_boot_argn("modem_map", &n, sizeof(n));
	return n;
}

static void map_rx(uint32_t node, uint32_t port, const uint8_t *m, size_t n)
{
	if (n < 7 || n > sizeof(map_reply) || m[0] != 2 || m[2] != 0x71 ||
	    m[4] || n != 7u + m[5] + 256u * m[6]) return;
	unsigned key = m[1] + 256u * m[3];
	if (__atomic_load_n(&map_pending, __ATOMIC_ACQUIRE) != key ||
	    node != map_node || port != map_port ||
	    !__atomic_compare_exchange_n(&map_pending, &key, ~0u, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) return;
	memcpy(map_reply, m, n);
	map_size = n;
	__atomic_store_n(&map_pending, 0, __ATOMIC_RELEASE);
}

static bool map_call(unsigned id, const uint8_t *body, unsigned len)
{
	uint8_t q[64] = { 0, 0, 0x71, (uint8_t)id, 0, (uint8_t)len, 0 };
	if (!uim_port || !map_port || uim_node != map_node || uim_port_number != map_port ||
	    len > sizeof(q) - 7 || map_seq >= 255) return false;
	q[1] = (uint8_t)++map_seq;
	if (len) memcpy(q + 7, body, len);
	__atomic_store_n(&map_pending, map_seq + 256u * id, __ATOMIC_RELEASE);
	int rc = qrtr_send(uim_port, map_node, map_port, q, 7 + len);
	tell("mpss: map: txn 71%02x msg %04x send %d\n", map_seq, id, rc);
	if (rc) return false;
	for (unsigned i = 0; i < 100; i++) {
		if (!__atomic_load_n(&map_pending, __ATOMIC_ACQUIRE)) {
			uint16_t n = 0;
			const uint8_t *r = qmi_tlv(map_reply, map_size, 2, &n);
			if (!r || n != 4) return false;
			unsigned result = r[0] + 256u*r[1], error = r[2] + 256u*r[3];
			tell("mpss: map: txn 71%02x msg %04x result %u/%u (error 0x%04x)\n", map_seq, id, result, error, error);
			if (id == 0x38 && body[3] == 2) {
				prov2_result = result;
				prov2_error = error;
			}
			return !result && !error;
		}
		sleep_ms(50);
	}
	tell("mpss: map: timeout, state unknown; no retry of writes\n");
	return false;
}

static unsigned map_read(void)
{
	uint16_t n = 0;
	if (!map_call(0x63, NULL, 0)) return 0;
	const uint8_t *v = qmi_tlv(map_reply, map_size, 0x10, &n);
	if (!v || n != 9 || v[0] != 2) return 0;
	if (v[4] || v[8]) return 0;
	uint32_t a = le32(v+1), b = le32(v+5);
	tell("mpss: map: L1=P%u L2=P%u\n", a, b);
	map_pair = a == 1 && b == 2 ? 12 : a == 2 && b == 1 ? 21 : 0;
	return map_pair;
}

struct map_card {
	unsigned gw, apps, state, len;
	uint8_t aid[32];
};

static bool map_cards(struct map_card *c)
{
	uint16_t n = 0;
	if (!map_call(0x2f, NULL, 0)) return false;
	const uint8_t *v = qmi_tlv(map_reply, map_size, 0x10, &n);
	if (!v || n < 9 || v[8] != 2) return false;
	card_answers++;
	memset(c, 0, 2 * sizeof(*c));
	unsigned at = 9;
	for (unsigned i = 0; i < 2; i++) {
		if (at + 6 > n) return false;
		c[i].gw = v[i*4] + 256u*v[i*4+1];
		unsigned card = v[at], apps = v[at+5];
		c[i].apps = apps;
		at += 6;
		for (unsigned j = 0; j < apps; j++) {
			if (at + 14 > n) return false;
			unsigned len = v[at+6];
			if (at + 14 + len > n) return false;
			if (card == 1 && !j && v[at] == 2 && len && len <= sizeof(c[i].aid)) {
				c[i].state = v[at+1];
				c[i].len = len;
				memcpy(c[i].aid, v+at+7, len);
			}
			at += 14 + len;
		}
		tell("mpss: map: L%u card %u apps %u USIM0 state %u aidLen %u\n",
		    i+1, card, apps, c[i].state, c[i].len);
	}
	if (at != n) return false;
	map_primary = c[0].gw;
	sim_secondary_gw = c[1].gw;
	tell("mpss: map: GW %04x/%04x\n", c[0].gw, c[1].gw);
	return true;
}

static bool map_run(unsigned mode)
{
	struct map_card c[2];
	uint16_t n = 0;
	unsigned target = mode == 2 ? 21 : 12;
	bool sent[2] = { false, false };
	map_node = uim_node;
	map_port = uim_port_number;
	if (mode == 1) {
		/* Prefer the known read, then try the optional mapping query.
		 * Never reuse the reply buffer following a transport timeout. */
		bool cards = map_cards(c);
		if (__atomic_load_n(&map_pending, __ATOMIC_ACQUIRE)) return false;
		unsigned pair = map_read();
		tell("mpss: map: inspect cards=%u pair=%u capabilities unqueried\n", (unsigned)cards, pair);
		return cards && pair != 0;
	}
	if (!map_call(0x1e, NULL, 0)) return false;
	const uint8_t *v = qmi_tlv(map_reply, map_size, 0x10, &n);
	if (!v || n < 15 || 2u + v[0] + 256u*v[1] != n) return false;
	tell("mpss: map: supported 62=%u 63=%u 38=%u\n", (v[14]>>2)&1, (v[14]>>3)&1, v[9]&1);
	map_caps = v[14] & 12;
	if (!(v[14]&8)) return false;
	unsigned caps = v[14], sessions = v[9];
	unsigned initial = map_read();
	if (!initial || !map_cards(c)) return false;
	if (mode == 4) return initial == 21 && c[0].apps == 3 && c[1].apps == 2 &&
	    !c[0].gw && c[1].gw == 0x100 && c[0].state == 7 && c[1].state == 7;
	if (mode > 3 || !option("modem_data_off") || option("modem_sim_slot") || !(sessions&1)) return false;
	if (initial != target) {
		uint8_t req[] = { 1,9,0,2, (uint8_t)(target/10),0,0,0, (uint8_t)(target%10),0,0,0 };
		if (!(caps&4) || c[0].state != 7 || c[1].state != 7 ||
		    c[0].apps != initial/10+1 || c[1].apps != initial%10+1) return false;
		map_step = 2;
		tell("mpss: map: requesting %u (L1,L2) once\n", target);
		if (!map_call(0x62, req, sizeof(req))) return false;
	}
	for (unsigned k = 0; k < 16; k++) {
		sleep_ms(1000);
		unsigned pair = map_read();
		if (!pair || !map_cards(c)) return false;
		if (pair != target || c[0].apps != target/10+1 || c[1].apps != target%10+1) continue;
		if ((c[0].gw != 0xffff && c[0].gw != 0) || (c[1].gw != 0xffff && c[1].gw != 0x100)) return false;
		if ((c[0].state != 1 && c[0].state != 7) || (c[1].state != 1 && c[1].state != 7)) continue;
		if (!c[0].gw && c[1].gw == 0x100 && c[0].state == 7 && c[1].state == 7) return true;
		unsigned i = c[0].gw == 0xffff ? 0 : 1;
		if (sent[i] || c[i].gw != 0xffff || (i && c[0].state != 7)) continue;
		uint8_t req[42] = { 1,2,0,(uint8_t)(2*i),1, 0x10,(uint8_t)(2+c[i].len),0,(uint8_t)(1+i),(uint8_t)c[i].len };
		memcpy(req+10, c[i].aid, c[i].len);
		sent[i] = true;
		map_step = 3+i;
		if (i) prov2_sent++;
		tell("mpss: map: activate session %u L%u USIM0 aidLen %u\n", 2*i, i+1, c[i].len);
		if (!map_call(0x38, req, 10+c[i].len)) return false;
	}
	return false;
}


static int qrtr_send(unsigned p,unsigned node,unsigned port,const uint8_t*q,size_t len){
 assert(p==3 && len==7u+q[5]);
 uint8_t r[256]={2,q[1],q[2],q[3],0,0,0,2,4,0,0,0,0,0,16,0,0},*v=r+17;
 unsigned n=0;
 switch(q[3]){
 case 0x1e:assert(scenario!=0 && scenario!=13);if(scenario==14){r[10]=1;r[12]=71;break;}n=15;v[0]=13;v[9]=1;v[14]=scenario==2?8:12;break;
 case 0x63:if(scenario==13){r[10]=1;r[12]=71;break;}n=9;v[0]=2;v[1]=pair/10;v[5]=pair%10;break;
 case 0x62:
 assert(++writes==1 && len==19 && q[7]==1 && q[8]==9 && q[10]==2 && q[11]+q[15]==3);
 if(scenario==3){r[10]=r[12]=1;break;}
 if(scenario==4)return 0;
 if(scenario!=5){pair=q[11]*10+q[15];gw[0]=gw[1]=65535;}
 break;
 case 0x2f:
 n=9;v[8]=2;
 for(unsigned i=0;i<2;i++){
 v[4*i]=gw[i];v[4*i+1]=gw[i]>>8;
 unsigned phys=i?pair%10:pair/10;
 unsigned count=(scenario==6 && writes && i)?0:phys+1;
 v[n]=count!=0;v[n+5]=count;n+=6;
 for(unsigned j=0;j<count;j++){
 v[n]=j?5:2;v[n+1]=writes && gw[i]==65535?1:7;v[n+6]=12;v[n+7]=phys;n+=26;
 }
 }
 if(scenario==7)n--;
 break;
 case 0x38:{
 unsigned i=q[10]/2;
 assert(i==changes++ && i<2 && len==29 && q[5]==22 && q[7]==1 && q[8]==2 && q[11]==1 && q[12]==16 && q[13]==14 && q[15]==i+1 && q[16]==12 && q[17]==(i?pair%10:pair/10));
 if(scenario==8){r[10]=1;r[12]=3;}else gw[i]=i*256;
 break;}
 default:assert(0);
 }
 unsigned size=n?17+n:14;
 r[5]=size-7;r[15]=n;
 map_rx(node,port+1,r,size);
 assert(map_pending);
 map_rx(node,port,r,size);
 return 0;
}
int main(void){
 assert(map_mode()==0);
 for(scenario=0;scenario<15;scenario++){
 map_pending=map_seq=changes=writes=0;
 pair=scenario>=10?21:12;gw[0]=0;gw[1]=scenario>=10?256:65535;
 unsigned mode=(scenario==0 || scenario==13)?1:scenario==10?3:scenario==12?4:2;
 bool ok=map_run(mode);
 assert(ok==(scenario<2 || (scenario>=10 && scenario<=12)));
 if(mode==1)assert(map_seq==2 && map_reply[3]==0x63);
 assert(writes==(scenario==1 || (scenario>=3 && scenario<=6) || scenario==8 || scenario==10));
 assert(changes==(scenario==1 || scenario==10?2:scenario==8?1:0));
 if(ok && mode!=1) assert(pair==(mode==3?12:21) && gw[0]==0 && gw[1]==256);
 }
 puts("15 scenarios passed");
}
