#pragma once
struct lwip_part { unsigned recv, xmit, drop, memerr, chkerr, err; }; struct lwip_all { lwip_part tcp, ip; }; static lwip_all lwip_stats;
