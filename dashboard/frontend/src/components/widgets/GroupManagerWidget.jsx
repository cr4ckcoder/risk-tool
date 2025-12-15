import React, { useState, useEffect } from 'react';
import { Folder, FolderOpen, Tag, ChevronRight, ChevronDown, Save, X } from 'lucide-react';

// Helper to build tree from paths
const buildTree = (groups) => {
    const root = {};

    groups.forEach(group => {
        // Only split on backslash as requested by user
        const parts = group.path.split('\\');
        let current = root;

        parts.forEach((part, index) => {
            if (!current[part]) {
                current[part] = {
                    name: part,
                    fullPath: parts.slice(0, index + 1).join('\\'),
                    children: {},
                    data: (index === parts.length - 1) ? group : null // Attach group data at the node if it matches exact path
                };
            }
            // If we are at an intermediate node that IS also a real group (not guaranteed but possible), 
            // the 'data' field might get populated later or earlier.
            // Wait, logic above only populates 'data' if it's the leaf of THIS path iteration.
            // But 'CRM' comes before 'CRM\STP'. So 'CRM' part will be created, and data attached.
            // Then 'CRM\STP' comes, traverses 'CRM', finds it exists, goes to 'STP'.
            // So we need to ensure we don't overwrite existing node structure, just update data if missing.

            if (index === parts.length - 1) {
                current[part].data = group;
            }

            current = current[part].children;
        });
    });
    return root;
};

// Helper to sort nodes: Folders first, then alphabetical
const sortNodes = (nodes) => {
    return nodes.sort((a, b) => {
        const aHasChildren = Object.keys(a.children).length > 0;
        const bHasChildren = Object.keys(b.children).length > 0;

        if (aHasChildren && !bHasChildren) return -1;
        if (!aHasChildren && bHasChildren) return 1;

        return a.name.localeCompare(b.name);
    });
};

import { Card, CardContent, CardHeader, CardTitle } from "@/components/ui/card";
import { Button } from "@/components/ui/button";
import { Input } from "@/components/ui/input";
import { Badge } from "@/components/ui/badge";

const TreeNode = ({ node, onAddTag, onRemoveTag }) => {
    const [isOpen, setIsOpen] = useState(false);
    const [isAdding, setIsAdding] = useState(false);
    const [newTag, setNewTag] = useState('');

    const hasChildren = Object.keys(node.children).length > 0;
    const tags = node.data?.tag ? node.data.tag.split(',').filter(t => t) : [];

    const handleAdd = () => {
        if (newTag.trim()) {
            onAddTag(node.fullPath, newTag.trim());
            setNewTag('');
            setIsAdding(false);
        }
    };

    return (
        <div className="relative">
            {/* Tree Line Connector */}
            <div className={`absolute left-[1.1rem] top-0 bottom-0 w-px bg-border ${!hasChildren && !Object.keys(node.children).length ? 'hidden' : ''}`} />

            <div className="flex items-center gap-2 py-2 hover:bg-accent/50 rounded px-2 group transition-colors relative z-10">
                <Button
                    variant="ghost"
                    size="icon"
                    className={`h-5 w-5 p-0 hover:bg-transparent ${!hasChildren ? 'invisible' : ''}`}
                    onClick={() => setIsOpen(!isOpen)}
                >
                    {isOpen ? <ChevronDown size={14} className="text-muted-foreground" /> : <ChevronRight size={14} className="text-muted-foreground" />}
                </Button>

                {isOpen ? <FolderOpen size={16} className="text-primary" /> : <Folder size={16} className="text-primary/70" />}

                <span className="text-sm font-medium text-foreground">{node.name}</span>

                {/* Tag Chips - Next to name */}
                <div className="flex items-center gap-1 ml-2">
                    {tags.map(tag => (
                        <Badge key={tag} variant="secondary" className="px-1.5 py-0 text-[0.65rem] h-5 gap-1 hover:bg-secondary/80">
                            {tag}
                            <div
                                role="button"
                                onClick={(e) => { e.stopPropagation(); onRemoveTag(node.fullPath, tag); }}
                                className="ml-0.5 hover:text-destructive cursor-pointer"
                            >
                                <X size={10} />
                            </div>
                        </Badge>
                    ))}
                </div>

                <div className="flex items-center gap-2 ml-auto">
                    {/* Add Tag Button/Input */}
                    {isAdding ? (
                        <div className="flex items-center gap-1 animate-in fade-in zoom-in duration-200">
                            <Input
                                value={newTag}
                                onChange={(e) => setNewTag(e.target.value)}
                                className="h-6 w-24 text-xs px-1"
                                placeholder="Tag..."
                                autoFocus
                                onClick={(e) => e.stopPropagation()}
                                onKeyDown={(e) => e.key === 'Enter' && handleAdd()}
                            />
                            <Button size="icon" variant="ghost" className="h-6 w-6 text-green-500 hover:text-green-400 hover:bg-green-500/10" onClick={handleAdd}><Save size={12} /></Button>
                            <Button size="icon" variant="ghost" className="h-6 w-6 text-red-500 hover:text-red-400 hover:bg-red-500/10" onClick={() => setIsAdding(false)}><X size={12} /></Button>
                        </div>
                    ) : (
                        <Button
                            variant="ghost"
                            size="icon"
                            className="h-6 w-6 opacity-0 group-hover:opacity-100 transition-all text-muted-foreground hover:text-foreground"
                            onClick={(e) => { e.stopPropagation(); setIsAdding(true); }}
                            title="Add Tag"
                        >
                            <Tag size={12} />
                        </Button>
                    )}
                </div>
            </div>

            {isOpen && hasChildren && (
                <div className="ml-6 border-l border-border pl-2 relative">
                    {sortNodes(Object.values(node.children)).map(child => (
                        <TreeNode key={child.fullPath} node={child} onAddTag={onAddTag} onRemoveTag={onRemoveTag} />
                    ))}
                </div>
            )}
        </div>
    );
};

const GroupManagerWidget = () => {
    const [tree, setTree] = useState({});
    const [loading, setLoading] = useState(true);

    const fetchGroups = async () => {
        try {
            const res = await fetch('http://localhost:8000/api/groups');
            const data = await res.json();
            setTree(buildTree(data));
        } catch (e) {
            console.error("Failed to fetch groups", e);
        } finally {
            setLoading(false);
        }
    };

    useEffect(() => {
        fetchGroups();
    }, []);

    const handleAddTag = async (path, tag) => {
        try {
            await fetch('http://localhost:8000/api/groups/tag/add', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ path, tag })
            });
            fetchGroups();
        } catch (e) {
            console.error("Failed to add tag", e);
        }
    };

    const handleRemoveTag = async (path, tag) => {
        if (!confirm(`Remove tag "${tag}" from ${path} and all descendants?`)) return;

        try {
            await fetch('http://localhost:8000/api/groups/tag/remove', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ path, tag })
            });
            fetchGroups();
        } catch (e) {
            console.error("Failed to remove tag", e);
        }
    };

    if (loading) return <div>Loading Groups...</div>;

    return (
        <Card className="h-full flex flex-col border-border bg-card">
            <CardHeader className="py-3 px-4 border-b border-border">
                <CardTitle className="text-sm font-medium flex items-center gap-2">
                    <FolderOpen className="text-primary h-4 w-4" /> Group Management
                </CardTitle>
            </CardHeader>
            <CardContent className="flex-1 overflow-auto p-2 scrollbar-thin">
                {sortNodes(Object.values(tree)).map(node => (
                    <TreeNode key={node.fullPath} node={node} onAddTag={handleAddTag} onRemoveTag={handleRemoveTag} />
                ))}
                {Object.keys(tree).length === 0 && (
                    <div className="text-muted-foreground text-sm italic p-4 text-center">No groups found. waiting for MT5...</div>
                )}
            </CardContent>
        </Card>
    );
};

export default GroupManagerWidget;
