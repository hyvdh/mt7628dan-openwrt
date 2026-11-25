/*
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License version 2 as published
 * by the Free Software Foundation.
 *
 * Copyright (C) 2008 Imre Kaloz <kaloz@openwrt.org>
 * Copyright (C) 2008-2009 Gabor Juhos <juhosg@openwrt.org>
 * Copyright (C) 2013 John Crispin <john@phrozen.org>
 */

#include <linux/io.h>
#include <linux/clk.h>
#include <linux/export.h>
#include <linux/init.h>
#include <linux/sizes.h>
#include <linux/of_fdt.h>
#include <linux/kernel.h>
#include <linux/bootmem.h>
#include <linux/of_platform.h>
#include <linux/of_address.h>
#include <linux/device.h>
#include <linux/major.h>
#include <linux/root_dev.h>
#include <linux/mtd/mtd.h>

#include <asm/reboot.h>
#include <asm/bootinfo.h>
#include <asm/addrspace.h>
#include <asm/prom.h>

#include "common.h"

__iomem void *rt_sysc_membase;
__iomem void *rt_memc_membase;
EXPORT_SYMBOL_GPL(rt_sysc_membase);

__iomem void *plat_of_remap_node(const char *node)
{
	struct resource res;
	struct device_node *np;

	np = of_find_compatible_node(NULL, NULL, node);
	if (!np)
		panic("Failed to find %s node", node);

	if (of_address_to_resource(np, 0, &res))
		panic("Failed to get resource for %s", node);

	if (!request_mem_region(res.start,
				resource_size(&res),
				res.name))
		panic("Failed to request resources for %s", node);

	return ioremap_nocache(res.start, resource_size(&res));
}

void __init device_tree_init(void)
{
	unflatten_and_copy_device_tree();
}

static int memory_dtb;

static int __init early_init_dt_find_memory(unsigned long node,
				const char *uname, int depth, void *data)
{
	if (depth == 1 && !strcmp(uname, "memory@0"))
		memory_dtb = 1;

	return 0;
}

void __init plat_mem_setup(void)
{
	void *dtb = NULL;

	set_io_port_base(KSEG1);

	/*
	 * Load the builtin devicetree. This causes the chosen node to be
	 * parsed resulting in our memory appearing. fw_passed_dtb is used
	 * by CONFIG_MIPS_APPENDED_RAW_DTB as well.
	 */
	if (fw_passed_dtb)
		dtb = (void *)fw_passed_dtb;
	else if (__dtb_start != __dtb_end)
		dtb = (void *)__dtb_start;

	__dt_setup_arch(dtb);

	if (!arcs_cmdline[0])
		strlcpy(arcs_cmdline, boot_command_line, COMMAND_LINE_SIZE);

	of_scan_flat_dt(early_init_dt_find_memory, NULL);
	if (memory_dtb)
		of_scan_flat_dt(early_init_dt_scan_memory, NULL);
	else if (soc_info.mem_size)
		add_memory_region(soc_info.mem_base, soc_info.mem_size * SZ_1M,
				  BOOT_MEM_RAM);
	else
		detect_memory_region(soc_info.mem_base,
				     soc_info.mem_size_min * SZ_1M,
				     soc_info.mem_size_max * SZ_1M);
}

static int __init plat_of_setup(void)
{
	__dt_register_buses(soc_info.compatible, "palmbus");

	/* make sure that the reset controller is setup early */
	ralink_rst_init();

	return 0;
}

arch_initcall(plat_of_setup);

/*
 * A/B 双槽根文件系统选择 (hydg02 板级扩展)
 *
 * U-Boot 启动时把 "ab_slot=A" 或 "ab_slot=B" 注入 bootargs
 * (见 u-boot lib_mips/ab_slot.c)。内核据此选择对应槽位
 * (firmware_a / firmware_b) 内部的 "rootfs" 分区作为根文件系统,
 * 而不是 stock 逻辑的"第一个 rootfs"(恒为 A 槽)。
 *
 * 按槽位名而非 mtd 序号选择, 对端槽缺失或损坏导致序号漂移时
 * 仍然正确 (例如 OTA 写 A 失败后回退到 B 槽启动)。
 *
 * 无 ab_slot 参数时完全不介入, 单分区板保持 stock 行为。
 */
static int ab_slot;		/* 0 = 无参数, 'A' 或 'B' */

static int __init ab_slot_setup(char *str)
{
	if (str[0] == 'A' || str[0] == 'B')
		ab_slot = str[0];
	return 1;
}
__setup("ab_slot=", ab_slot_setup);

/* 取分区的父 mtd 设备; 仅接受 "mtdN" 命名的父 (即另一个 mtd 分区) */
static struct mtd_info * __init ab_slot_parent_mtd(struct mtd_info *mtd)
{
	struct device *pdev = mtd->dev.parent;
	const char *n;
	struct mtd_info *fw;

	if (!pdev)
		return NULL;

	n = dev_name(pdev);
	if (strncmp(n, "mtd", 3) != 0 || n[3] < '0' || n[3] > '9')
		return NULL;	/* 父不是 mtd 设备 (如 spi 控制器) */

	fw = dev_get_drvdata(pdev);
	if (!fw || !fw->name)
		return NULL;

	return fw;
}

/* mtd 设备号上界 (本板 7~13 个, 32 覆盖绰绰有余) */
#define AB_SLOT_MAX_MTD		32

static int __init ab_slot_pick_rootfs(void)
{
	struct mtd_info *mtd;
	int i;

	if (!ab_slot)
		return 0;	/* stock 行为: 第一个 rootfs 已在注册时胜出 */

	for (i = 0; i < AB_SLOT_MAX_MTD; i++) {
		struct mtd_info *fw;

		mtd = get_mtd_device(NULL, i);
		if (IS_ERR(mtd))
			continue;

		if (strcmp(mtd->name, "rootfs") != 0) {
			put_mtd_device(mtd);
			continue;
		}

		fw = ab_slot_parent_mtd(mtd);
		if (fw && (!strcmp(fw->name, "firmware") ||
			   (ab_slot == 'A' && !strcmp(fw->name, "firmware_a")) ||
			   (ab_slot == 'B' && !strcmp(fw->name, "firmware_b")))) {
			pr_notice("ab_slot %c: root filesystem = mtd%d (%s in %s)\n",
				  ab_slot, mtd->index, mtd->name, fw->name);
			ROOT_DEV = MKDEV(MTD_BLOCK_MAJOR, mtd->index);
			put_mtd_device(mtd);
			return 0;
		}
		put_mtd_device(mtd);
	}

	pr_warn("ab_slot %c: no matching rootfs partition found, "
		"keeping default\n", ab_slot);
	return 0;
}
/* 必须晚于全部 mtd 设备注册 (spi-nor 探测), 早于 prepare_namespace() */
late_initcall(ab_slot_pick_rootfs);
